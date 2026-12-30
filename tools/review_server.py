#!/usr/bin/env python3
"""Authenticated local operator-review API for the Prishtina ANPR MVP.

Run behind a TLS-terminating reverse proxy for any non-loopback deployment.
Tokens are stored as SHA-256 digests in ANPR_API_TOKENS_JSON; raw tokens are
never written to disk or logged. This service makes review decisions only.
"""
from __future__ import annotations

import argparse
from contextlib import closing
import csv
import hashlib
import hmac
import io
import json
import mimetypes
import os
import re
import secrets
import sqlite3
import sys
import threading
import uuid
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlsplit

MAX_BODY = 1024 * 1024
ROLES = {"reviewer", "supervisor", "auditor", "legal_admin", "system_admin"}
EVENT_ID = re.compile(r"^[A-Za-z0-9_-]{1,64}$")
PLATE = re.compile(r"^[A-Z0-9 -]{0,16}$")
STATUSES = {"PENDING_REVIEW", "APPROVED", "REJECTED", "EVIDENCE_INVALID", "ARCHIVED"}


def utc_now() -> str:
    return datetime.now(timezone.utc).isoformat(timespec="milliseconds").replace("+00:00", "Z")


def canonical_json(value: object) -> str:
    return json.dumps(value, ensure_ascii=False, sort_keys=True, separators=(",", ":"))


def audit_hash(previous: str, occurred: str, actor: str, action: str,
               entity_type: str, entity_id: str, details_json: str) -> str:
    payload = "\n".join((previous, occurred, actor, action, entity_type, entity_id, details_json))
    return hashlib.sha256(payload.encode("utf-8")).hexdigest()


def load_tokens(raw: str) -> dict[str, dict[str, str]]:
    try:
        parsed = json.loads(raw)
    except (TypeError, json.JSONDecodeError) as exc:
        raise ValueError("ANPR_API_TOKENS_JSON must be valid JSON") from exc
    if not isinstance(parsed, dict) or not parsed:
        raise ValueError("at least one API token must be configured")
    tokens = {}
    for subject, entry in parsed.items():
        if not isinstance(subject, str) or not subject or not isinstance(entry, dict):
            raise ValueError("invalid token subject entry")
        role, digest = entry.get("role"), entry.get("sha256")
        if role not in ROLES or not isinstance(digest, str) or not re.fullmatch(r"[0-9a-f]{64}", digest):
            raise ValueError("each token needs a supported role and lowercase SHA-256 digest")
        tokens[subject] = {"role": role, "sha256": digest}
    return tokens


def connect(db_path: Path) -> sqlite3.Connection:
    db = sqlite3.connect(db_path, timeout=5, isolation_level=None)
    db.row_factory = sqlite3.Row
    db.execute("PRAGMA foreign_keys=ON")
    db.execute("PRAGMA busy_timeout=5000")
    return db


def verify_package(db: sqlite3.Connection, evidence_root: Path, event_id: str) -> tuple[bool, str]:
    rows = db.execute("SELECT artifact_type,relative_path,sha256_hex,byte_length FROM evidence_files WHERE event_id=?", (event_id,)).fetchall()
    by_name = {row["artifact_type"]: row for row in rows}
    required = {"raw_scene.jpg", "scene_wide.jpg", "vehicle_crop.jpg", "plate_crop.jpg", "evidence.json", "manifest.json"}
    if not required.issubset(by_name):
        return False, "required evidence records are missing"
    directory = (evidence_root / event_id).resolve()
    if not directory.is_relative_to(evidence_root.resolve()):
        return False, "evidence path escapes configured root"
    contents: dict[str, bytes] = {}
    for name, row in by_name.items():
        relative = Path(row["relative_path"])
        if relative.is_absolute() or len(relative.parts) != 1 or relative.name in {".", ".."}:
            return False, "unsafe evidence path in database"
        path = directory / relative
        try:
            if path.is_symlink() or not path.is_file():
                return False, "evidence artifact is missing or is a symlink"
            data = path.read_bytes()
        except OSError:
            return False, "evidence artifact cannot be read"
        if len(data) != row["byte_length"] or not hmac.compare_digest(hashlib.sha256(data).hexdigest(), row["sha256_hex"]):
            return False, "evidence hash or length mismatch: " + name
        contents[name] = data
    try:
        manifest = json.loads(contents["manifest.json"])
        if manifest.get("event_id") != event_id or manifest.get("algorithm") != "SHA-256" or not isinstance(manifest.get("files"), list):
            return False, "invalid or mismatched evidence manifest"
        manifest_names = set()
        for item in manifest["files"]:
            name = item["name"]
            if name in manifest_names or name not in by_name or name == "manifest.json":
                return False, "manifest contains an unexpected artifact"
            manifest_names.add(name)
            if item.get("sha256") != by_name[name]["sha256_hex"] or item.get("byte_length") != by_name[name]["byte_length"]:
                return False, "manifest record differs from stored evidence record"
        if manifest_names != set(by_name) - {"manifest.json"}:
            return False, "manifest artifact set does not match database"
    except (ValueError, TypeError, KeyError):
        return False, "malformed evidence manifest"
    return True, "verified"


def append_audit(db: sqlite3.Connection, actor: str, action: str,
                 entity_type: str, entity_id: str, details: dict) -> None:
    own_transaction = not db.in_transaction
    if own_transaction:
        db.execute("BEGIN IMMEDIATE")
    occurred, audit_id = utc_now(), str(uuid.uuid4())
    previous = db.execute("SELECT record_hash FROM audit_log ORDER BY rowid DESC LIMIT 1").fetchone()
    previous_hash = previous[0] if previous else ""
    details_json = canonical_json(details)
    digest = audit_hash(previous_hash, occurred, actor, action, entity_type, entity_id, details_json)
    db.execute("INSERT INTO audit_log(audit_id,occurred_at_utc,actor_subject,action,entity_type,entity_id,details_json,previous_hash,record_hash) VALUES(?,?,?,?,?,?,?,?,?)",
               (audit_id, occurred, actor, action, entity_type, entity_id, details_json, previous_hash, digest))
    if own_transaction:
        db.commit()


def handler_factory(db_path: Path, evidence_root: Path, tokens: dict[str, dict[str, str]], ui_root: Path):
    class Handler(BaseHTTPRequestHandler):
        server_version = "PrishtinaReview/1.0"

        def log_message(self, fmt, *args):
            # HTTP paths can include identifiers; never log headers or request bodies.
            sys.stderr.write("review-api %s %s\n" % (self.log_date_time_string(), fmt % args))

        def reply(self, status: int, value: object, content_type="application/json; charset=utf-8"):
            body = value if isinstance(value, bytes) else json.dumps(value, ensure_ascii=False).encode("utf-8")
            self.send_response(status)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("X-Content-Type-Options", "nosniff")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Security-Policy", "default-src 'self'; img-src 'self' data:; style-src 'self'; script-src 'self'; object-src 'none'; base-uri 'none'; frame-ancestors 'none'")
            self.end_headers()
            self.wfile.write(body)

        def fail(self, status: int, code: str, message: str):
            self.reply(status, {"error": {"code": code, "message": message}})

        def actor(self, roles: set[str] | None = None):
            auth = self.headers.get("Authorization", "")
            if not auth.startswith("Bearer "):
                self.fail(401, "AUTH_REQUIRED", "Bearer token required")
                return None
            digest = hashlib.sha256(auth[7:].encode("utf-8")).hexdigest()
            for subject, entry in tokens.items():
                if hmac.compare_digest(digest, entry["sha256"]):
                    if roles and entry["role"] not in roles:
                        self.fail(403, "AUTH_FORBIDDEN", "role is not permitted for this operation")
                        return None
                    return subject, entry["role"]
            self.fail(401, "AUTH_INVALID", "invalid bearer token")
            return None

        def body_json(self):
            try:
                size = int(self.headers.get("Content-Length", "0"))
                if size < 0 or size > MAX_BODY:
                    self.fail(413, "BODY_TOO_LARGE", "request body exceeds limit")
                    return None
                value = json.loads(self.rfile.read(size) or b"{}")
                if not isinstance(value, dict):
                    raise ValueError("body must be a JSON object")
                return value
            except (ValueError, json.JSONDecodeError, UnicodeDecodeError):
                self.fail(400, "INVALID_JSON", "request body must be a JSON object")
                return None

        def do_GET(self):
            parsed = urlsplit(self.path)
            path, query = parsed.path, parse_qs(parsed.query)
            if path == "/" or path in {"/app.js", "/style.css"}:
                leaf = "index.html" if path == "/" else path[1:]
                target = (ui_root / leaf).resolve()
                if not target.is_relative_to(ui_root.resolve()) or not target.is_file():
                    return self.fail(404, "NOT_FOUND", "page not found")
                return self.reply(200, target.read_bytes(), mimetypes.guess_type(leaf)[0] or "text/plain")
            actor = self.actor({"reviewer", "supervisor", "auditor", "legal_admin"})
            if not actor:
                return
            subject, role = actor
            try:
                with closing(connect(db_path)) as db:
                    if path == "/api/events":
                        limit = min(100, max(1, int(query.get("limit", ["25"])[0])))
                        offset = max(0, int(query.get("offset", ["0"])[0]))
                        clauses, params = [], []
                        for key, column in (("status", "event_status"), ("camera_id", "camera_id"), ("violation_type", "event_type")):
                            if query.get(key): clauses.append(column + "=?"); params.append(query[key][0])
                        if query.get("from_utc"): clauses.append("occurred_at_utc>=?"); params.append(query["from_utc"][0])
                        if query.get("to_utc"): clauses.append("occurred_at_utc<=?"); params.append(query["to_utc"][0])
                        where = " WHERE " + " AND ".join(clauses) if clauses else ""
                        total = db.execute("SELECT count(*) FROM violation_events" + where, params).fetchone()[0]
                        rows = db.execute("SELECT event_id,camera_id,zone_id,event_type,event_status,occurred_at_utc,dwell_duration_sec,technical_confidence,original_ocr_text,original_ocr_confidence,corrected_plate_text,legal_assessment_status,legal_reference_id,legal_version_id FROM violation_events" + where + " ORDER BY occurred_at_utc DESC LIMIT ? OFFSET ?", [*params, limit, offset]).fetchall()
                        append_audit(db, subject, "EVENT_QUEUE_VIEWED", "violation_event", "query", {"filters": {key: query[key][0] for key in ("status", "camera_id", "violation_type", "from_utc", "to_utc") if query.get(key)}, "limit": limit, "offset": offset})
                        db.commit()
                        return self.reply(200, {"events": [dict(row) for row in rows], "total": total, "limit": limit, "offset": offset})
                    if path == "/api/statistics":
                        rows = db.execute("SELECT event_status,count(*) AS count FROM violation_events GROUP BY event_status").fetchall()
                        append_audit(db, subject, "STATISTICS_VIEWED", "violation_event", "aggregate", {})
                        db.commit()
                        return self.reply(200, {"counts": {row["event_status"]: row["count"] for row in rows}})
                    if path == "/api/legal/provisions":
                        rows = db.execute("SELECT p.provision_id,p.provision_title,p.verified_summary,p.official_source_url,p.legal_version_id FROM legal_provisions p WHERE p.verification_status='VERIFIED' ORDER BY p.provision_title").fetchall()
                        append_audit(db, subject, "VERIFIED_PROVISIONS_VIEWED", "legal_provision", "verified", {"count": len(rows)})
                        db.commit()
                        return self.reply(200, {"provisions": [dict(row) for row in rows]})
                    if path == "/api/audit/verify":
                        if role not in {"supervisor", "auditor"}:
                            return self.fail(403, "AUTH_FORBIDDEN", "audit verification requires supervisor or auditor role")
                        rows = db.execute("SELECT occurred_at_utc,actor_subject,action,entity_type,entity_id,details_json,previous_hash,record_hash FROM audit_log ORDER BY rowid").fetchall()
                        previous = ""
                        for index, row in enumerate(rows):
                            expected = audit_hash(previous, row["occurred_at_utc"], row["actor_subject"], row["action"], row["entity_type"], row["entity_id"], row["details_json"])
                            if row["previous_hash"] != previous or not hmac.compare_digest(expected, row["record_hash"]):
                                return self.reply(409, {"error": {"code": "AUDIT_CHAIN_INVALID", "message": f"audit chain failed at record {index}"}})
                            previous = row["record_hash"]
                        append_audit(db, subject, "AUDIT_CHAIN_VERIFIED", "audit_log", "all", {"records_checked": len(rows)})
                        db.commit()
                        return self.reply(200, {"integrity": "VERIFIED", "records_checked": len(rows)})
                    match = re.fullmatch(r"/api/events/([A-Za-z0-9_-]{1,64})", path)
                    if match:
                        event_id = match.group(1)
                        row = db.execute("SELECT * FROM violation_events WHERE event_id=?", (event_id,)).fetchone()
                        if not row: return self.fail(404, "NOT_FOUND", "event not found")
                        append_audit(db, subject, "EVENT_VIEWED", "violation_event", event_id, {"role": role})
                        db.commit()
                        return self.reply(200, {"event": dict(row)})
                    match = re.fullmatch(r"/api/events/([A-Za-z0-9_-]{1,64})/evidence", path)
                    if match:
                        event_id = match.group(1)
                        if not db.execute("SELECT 1 FROM violation_events WHERE event_id=?", (event_id,)).fetchone():
                            return self.fail(404, "NOT_FOUND", "event not found")
                        name = query.get("artifact", [""])[0]
                        if not EVENT_ID.fullmatch(event_id): return self.fail(400, "INVALID_ID", "invalid event id")
                        ok, reason = verify_package(db, evidence_root, event_id)
                        if not ok:
                            db.execute("UPDATE violation_events SET event_status='EVIDENCE_INVALID',updated_at_utc=? WHERE event_id=? AND event_status='PENDING_REVIEW'", (utc_now(), event_id))
                            append_audit(db, subject, "EVIDENCE_INTEGRITY_FAILED", "violation_event", event_id, {"reason": reason})
                            db.commit()
                            return self.fail(409, "EVIDENCE_INVALID", reason)
                        if not name:
                            append_audit(db, subject, "EVIDENCE_INDEX_VIEWED", "evidence_package", event_id, {"role": role})
                            db.commit()
                            return self.reply(200, {"event_id": event_id, "integrity": "VERIFIED", "artifacts": [r[0] for r in db.execute("SELECT artifact_type FROM evidence_files WHERE event_id=? ORDER BY artifact_type", (event_id,))]})
                        row = db.execute("SELECT relative_path FROM evidence_files WHERE event_id=? AND artifact_type=?", (event_id, name)).fetchone()
                        if not row: return self.fail(404, "NOT_FOUND", "evidence artifact not found")
                        target = (evidence_root / event_id / row["relative_path"]).resolve()
                        if not target.is_relative_to((evidence_root / event_id).resolve()): return self.fail(400, "INVALID_PATH", "invalid evidence path")
                        data = target.read_bytes()
                        recorded = db.execute("SELECT sha256_hex,byte_length FROM evidence_files WHERE event_id=? AND artifact_type=?", (event_id,name)).fetchone()
                        if len(data) != recorded["byte_length"] or not hmac.compare_digest(hashlib.sha256(data).hexdigest(), recorded["sha256_hex"]):
                            db.execute("UPDATE violation_events SET event_status='EVIDENCE_INVALID',updated_at_utc=? WHERE event_id=? AND event_status='PENDING_REVIEW'", (utc_now(),event_id))
                            append_audit(db,subject,"EVIDENCE_CHANGED_DURING_READ","violation_event",event_id,{"artifact":name})
                            db.commit()
                            return self.fail(409,"EVIDENCE_INVALID","evidence changed during read")
                        append_audit(db, subject, "EVIDENCE_VIEWED", "evidence_file", event_id, {"artifact": name, "role": role})
                        db.commit()
                        return self.reply(200, data, mimetypes.guess_type(name)[0] or "application/octet-stream")
                    if path == "/api/export":
                        if role not in {"supervisor", "auditor"}:
                            return self.fail(403, "AUTH_FORBIDDEN", "export requires supervisor or auditor role")
                        rows = db.execute("SELECT event_id,camera_id,zone_id,event_type,event_status,occurred_at_utc,dwell_duration_sec,technical_confidence,legal_assessment_status,legal_reference_id,legal_version_id FROM violation_events ORDER BY occurred_at_utc DESC LIMIT 10000").fetchall()
                        fmt = query.get("format", ["json"])[0]
                        data = [dict(row) for row in rows]
                        append_audit(db, subject, "EVENT_EXPORT", "violation_event", "bulk", {"format": fmt, "count": len(data)})
                        db.commit()
                        if fmt == "csv":
                            stream = io.StringIO(); writer = csv.DictWriter(stream, fieldnames=list(data[0]) if data else ["event_id"]); writer.writeheader()
                            for item in data:
                                writer.writerow({key:("'"+value if isinstance(value,str) and value.startswith(("=","+","-","@","\t","\r")) else value) for key,value in item.items()})
                            return self.reply(200, stream.getvalue().encode(), "text/csv; charset=utf-8")
                        if fmt != "json": return self.fail(400, "INVALID_FORMAT", "format must be csv or json")
                        return self.reply(200, {"events": data})
                return self.fail(404, "NOT_FOUND", "route not found")
            except (sqlite3.Error, ValueError, OSError) as exc:
                return self.fail(500, "INTERNAL_ERROR", "request could not be completed")

        def do_POST(self):
            match = re.fullmatch(r"/api/events/([A-Za-z0-9_-]{1,64})/(approve|reject)", urlsplit(self.path).path)
            if not match: return self.fail(404, "NOT_FOUND", "route not found")
            actor = self.actor({"reviewer", "supervisor"})
            if not actor: return
            event_id, action = match.groups()
            body = self.body_json()
            if body is None: return
            corrected = body.get("corrected_plate_text")
            if corrected is not None and (not isinstance(corrected, str) or not PLATE.fullmatch(corrected.strip().upper())):
                return self.fail(400, "INVALID_PLATE", "corrected plate contains unsupported characters or is too long")
            corrected = corrected.strip().upper() if corrected else None
            reason = body.get("reason", "")
            if action == "reject" and (not isinstance(reason, str) or not reason.strip() or len(reason) > 2000):
                return self.fail(400, "REJECTION_REASON_REQUIRED", "rejection requires a reason of at most 2000 characters")
            if action == "approve" and reason and (not isinstance(reason, str) or len(reason) > 2000):
                return self.fail(400, "INVALID_REASON", "reason must be a string of at most 2000 characters")
            subject, role = actor
            try:
                with closing(connect(db_path)) as db:
                    db.execute("BEGIN IMMEDIATE")
                    event = db.execute("SELECT event_status FROM violation_events WHERE event_id=?", (event_id,)).fetchone()
                    if not event:
                        db.rollback(); return self.fail(404, "NOT_FOUND", "event not found")
                    if event["event_status"] != "PENDING_REVIEW":
                        db.rollback(); return self.fail(409, "INVALID_STATE", "only pending events can be decided")
                    integrity_ok = 0
                    if action == "approve":
                        valid, explanation = verify_package(db, evidence_root, event_id)
                        if not valid:
                            db.execute("UPDATE violation_events SET event_status='EVIDENCE_INVALID',updated_at_utc=? WHERE event_id=?", (utc_now(), event_id))
                            append_audit(db, subject, "APPROVAL_BLOCKED_EVIDENCE_INVALID", "violation_event", event_id, {"reason": explanation})
                            db.commit()
                            return self.fail(409, "EVIDENCE_INVALID", explanation)
                        integrity_ok = 1
                    decision = "APPROVE" if action == "approve" else "REJECT"
                    status = "APPROVED" if action == "approve" else "REJECTED"
                    when, decision_id = utc_now(), str(uuid.uuid4())
                    db.execute("UPDATE violation_events SET event_status=?,corrected_plate_text=COALESCE(?,corrected_plate_text),updated_at_utc=? WHERE event_id=?", (status, corrected, when, event_id))
                    db.execute("INSERT INTO operator_decisions(decision_id,event_id,operator_subject,decision,reason,corrected_plate_text,evidence_integrity_ok,decided_at_utc) VALUES(?,?,?,?,?,?,?,?)", (decision_id,event_id,subject,decision,reason.strip() if isinstance(reason,str) else None,corrected,integrity_ok,when))
                    append_audit(db, subject, "EVENT_" + decision, "violation_event", event_id, {"decision_id": decision_id, "operator_role":role, "reason": reason.strip() if isinstance(reason,str) else None, "corrected_plate_text": corrected, "evidence_integrity_ok": bool(integrity_ok)})
                    db.commit()
                    return self.reply(200, {"event_id": event_id, "status": status, "decision_id": decision_id})
            except (sqlite3.Error, OSError) as exc:
                return self.fail(500, "DATABASE_ERROR", "decision could not be persisted")

        def do_OPTIONS(self):
            self.reply(405, {"error": {"code": "METHOD_NOT_ALLOWED", "message": "CORS is disabled; same-origin requests only"}})

    return Handler


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--db", default="data/events.db")
    parser.add_argument("--evidence-root", default="data/evidence")
    parser.add_argument("--ui-root", default="operator_ui")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8080)
    args = parser.parse_args()
    if args.host not in {"127.0.0.1", "::1", "localhost"} and os.environ.get("ANPR_TRUST_TLS_TERMINATOR") != "1":
        parser.error("non-loopback bind requires ANPR_TRUST_TLS_TERMINATOR=1 and a properly configured TLS reverse proxy")
    try:
        tokens = load_tokens(os.environ.get("ANPR_API_TOKENS_JSON", ""))
    except ValueError as exc:
        parser.error(str(exc))
    db_path, evidence_root, ui_root = Path(args.db).resolve(), Path(args.evidence_root).resolve(), Path(args.ui_root).resolve()
    if not db_path.is_file(): parser.error("database does not exist; initialize it before starting the review API")
    if not ui_root.is_dir(): parser.error("operator UI directory does not exist")
    server = ThreadingHTTPServer((args.host, args.port), handler_factory(db_path, evidence_root, tokens, ui_root))
    server.daemon_threads = True
    try:
        print(f"Review API listening on {args.host}:{args.port}", flush=True)
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.shutdown(); server.server_close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
