import hashlib
import io
import json
import sqlite3
import sys
import tempfile
from contextlib import closing
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import review_server  # noqa: E402


class ReviewApiTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.db_path = self.root / "events.db"
        self.evidence_root = self.root / "evidence"
        self.ui_root = ROOT / "operator_ui"
        with closing(sqlite3.connect(self.db_path)) as db:
            db.executescript((ROOT / "db/schema.sql").read_text())
            db.execute("INSERT INTO cameras(camera_id,display_name,source_type,created_at_utc,updated_at_utc) VALUES('C1','Test camera','synthetic','2026-01-01T00:00:00Z','2026-01-01T00:00:00Z')")
            db.execute("INSERT INTO zones(zone_id,camera_id,zone_type,geometry_json,coordinate_convention,config_version,created_at_utc) VALUES('Z1','C1','NO_PARKING','[]','normalized',1,'2026-01-01T00:00:00Z')")
            for event_id in ("event-1", "event-2", "event-3"):
                db.execute("INSERT INTO violation_events(event_id,camera_id,zone_id,event_type,event_status,occurred_at_utc,processed_at_utc,technical_confidence,original_ocr_text,original_ocr_confidence,legal_assessment_status,software_version,created_at_utc,updated_at_utc) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?)",
                           (event_id,"C1","Z1","POTENTIAL_NO_PARKING","PENDING_REVIEW","2026-01-01T00:00:00Z","2026-01-01T00:00:01Z",.9,"01-123-AB",.8,"LEGAL_REFERENCE_UNVERIFIED","test","2026-01-01T00:00:00Z","2026-01-01T00:00:01Z"))
            db.commit()
        self.add_package("event-1")
        self.token = "integration-test-token"
        self.tokens = {"test-reviewer": {"role": "reviewer", "sha256": hashlib.sha256(self.token.encode()).hexdigest()},
                       "test-auditor": {"role": "auditor", "sha256": hashlib.sha256(b"audit-token").hexdigest()}}
        self.handler_type = review_server.handler_factory(self.db_path, self.evidence_root, self.tokens, self.ui_root)

    def tearDown(self):
        self.temp.cleanup()

    def add_package(self, event_id):
        folder = self.evidence_root / event_id
        folder.mkdir(parents=True)
        artifacts = {"raw_scene.jpg": b"raw", "scene_wide.jpg": b"wide", "vehicle_crop.jpg": b"vehicle", "plate_crop.jpg": b"plate", "evidence.json": b"{}"}
        manifest_files = []
        for name, data in artifacts.items():
            (folder / name).write_bytes(data)
            manifest_files.append({"name": name, "sha256": hashlib.sha256(data).hexdigest(), "byte_length": len(data)})
        manifest = json.dumps({"event_id": event_id, "algorithm": "SHA-256", "files": manifest_files}, separators=(",", ":")).encode()
        (folder / "manifest.json").write_bytes(manifest)
        artifacts["manifest.json"] = manifest
        with closing(sqlite3.connect(self.db_path)) as db:
            for name, data in artifacts.items():
                db.execute("INSERT INTO evidence_files(evidence_file_id,event_id,artifact_type,relative_path,sha256_hex,byte_length,created_at_utc) VALUES(?,?,?,?,?,?,?)",
                           (event_id+"-"+name,event_id,name,name,hashlib.sha256(data).hexdigest(),len(data),"2026-01-01T00:00:00Z"))
            db.commit()

    def call(self, path, method="GET", body=None, token=None):
        handler = object.__new__(self.handler_type)
        handler.headers = {"Authorization": "Bearer " + token} if token is not None else {}
        raw = json.dumps(body).encode() if body is not None else b""
        handler.headers["Content-Length"] = str(len(raw))
        handler.path = path
        handler.rfile = io.BytesIO(raw)
        handler.wfile = io.BytesIO()
        headers = {}
        handler.send_response = lambda status: setattr(handler, "status", status)
        handler.send_header = lambda name, value: headers.__setitem__(name, value)
        handler.end_headers = lambda: None
        getattr(handler, "do_" + method)()
        return handler.status, handler.wfile.getvalue(), headers.get("Content-Type", "")

    def test_authentication_and_paginated_list(self):
        self.assertEqual(self.call("/api/events")[0], 401)
        status, data, _ = self.call("/api/events?limit=1", token=self.token)
        self.assertEqual(status, 200)
        self.assertEqual(json.loads(data)["total"], 3)
        self.assertEqual(len(json.loads(data)["events"]), 1)

    def test_evidence_download_approval_correction_and_audit(self):
        status, data, content_type = self.call("/api/events/event-1/evidence?artifact=scene_wide.jpg", token=self.token)
        self.assertEqual((status, data, content_type), (200, b"wide", "image/jpeg"))
        status, data, _ = self.call("/api/events/event-1/approve", "POST", {"corrected_plate_text":"01-123-AB"}, self.token)
        self.assertEqual(status, 200)
        self.assertEqual(json.loads(data)["status"], "APPROVED")
        status, data, _ = self.call("/api/audit/verify", token="audit-token")
        self.assertEqual(status, 200)
        self.assertEqual(json.loads(data)["integrity"], "VERIFIED")
        with closing(sqlite3.connect(self.db_path)) as db:
            self.assertEqual(db.execute("SELECT corrected_plate_text FROM violation_events WHERE event_id='event-1'").fetchone()[0], "01-123-AB")
            self.assertEqual(db.execute("SELECT decision,evidence_integrity_ok FROM operator_decisions WHERE event_id='event-1'").fetchone(), ("APPROVE",1))

    def test_reject_requires_reason_and_corrupt_evidence_blocks_approval(self):
        self.assertEqual(self.call("/api/events/event-1/reject", "POST", {}, self.token)[0], 400)
        status, _, _ = self.call("/api/events/event-2/approve", "POST", {}, self.token)
        self.assertEqual(status, 409)
        with closing(sqlite3.connect(self.db_path)) as db:
            self.assertEqual(db.execute("SELECT event_status FROM violation_events WHERE event_id='event-2'").fetchone()[0], "EVIDENCE_INVALID")
        status, data, _ = self.call("/api/events/event-3/reject", "POST", {"reason":"Insufficient evidence"}, self.token)
        self.assertEqual(status, 200)
        self.assertEqual(json.loads(data)["status"], "REJECTED")


if __name__ == "__main__":
    unittest.main()
