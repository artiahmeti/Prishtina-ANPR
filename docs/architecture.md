# Prishtina ANPR Enforcement Core — Phase 1 Foundation

**Status:** architecture and data foundation only. No Phase 2 processing implementation is included.  
**Purpose:** create reviewable interfaces and configuration/database contracts for a human-reviewed traffic monitoring system.  
**Decision boundary:** a detector produces observations; a technical rule produces a candidate; the legal engine provides a versioned, evidence-backed assessment; an authorized person makes any enforcement decision in an external competent workflow.

## 1. Component architecture

```mermaid
flowchart LR
  C[RTSP / file / synthetic] --> I[Ingest: scheduler + bounded queue]
  I --> D[Detector adapter: model-independent]
  D --> T[Tracker: persistent track + history]
  T --> Z[Zones + technical rules]
  T --> A[ANPR: localization, preprocess, OCR, voting]
  Z --> E[Candidate assembler]
  A --> E
  E --> L[Legal rules service: immutable version snapshot]
  L --> V[Evidence package + hashes]
  V --> DB[(SQLite WAL)]
  DB --> API[Authenticated review API]
  API --> UI[Operator review dashboard]
  UI -->|approve/reject with reason| API
  API --> AUD[Append-only audit event]
```

### Component boundaries

- **Ingest (`src/ingest/`)** owns capture time, processing time, reconnect policy, bounded buffering, and source health. A queue is bounded; overflow/backpressure policy is explicit per source (drop oldest for live preview, pause/skip only where source permits, never silently claim dropped frames were observed).
- **Vision (`src/vision/`)** exposes a model-independent `IDetector` contract and a normalized `Detection` (class, box, confidence, model/version, inference duration). YOLO output parsing belongs in adapters, not the interface. Tracker associates detections and retains observation times, representative points, class history, and confidence.
- **Rules (`src/rules/`)** consumes tracks and camera-specific zone geometry. It emits technical facts only. A no-parking candidate records measured dwell and displacement; a bus-lane candidate records qualifying occupancy evidence. Neither timer expiry nor geometric overlap itself establishes an offence.
- **ANPR (`src/anpr/`)** is an independent provider pipeline. OCR observations are immutable; normalized/candidate readings and operator correction are separate values. `UNREADABLE` is a valid result and must not be guessed into a plate.
- **Legal (`src/legal/`)** is a data-driven subsystem. It takes a technical event, zone restriction provenance, time, jurisdiction, and exception facts. Only exact provisions with verified source, effective interval, and current verification status can yield `POTENTIAL_BASIS_VERIFIED`; otherwise its result is `LEGAL_REFERENCE_UNVERIFIED`. It must not turn technical confidence into legal certainty or calculate a payable amount from an unverified mapping.
- **Evidence (`src/evidence/`)** receives the original frame before drawing, creates derived annotated/crop artifacts, hashes each file, and writes an atomic manifest. Hashes detect later byte changes; they do not prove camera authenticity, correct time, chain of custody before ingestion, or admissibility.
- **Database/API/UI** persist and expose only candidates. API authorization is the enforcement boundary; the browser never receives database credentials or unrestricted filesystem paths. Approval is blocked when evidence hash verification fails. Rejection requires a reason. Every view/export/correction/decision is auditable.

## 2. Data flow and threading

One source worker per camera reads frames and attaches `camera_id`, monotonically increasing `frame_id`, `capture_time_utc` (if trustworthy source metadata exists), `received_time_utc`, and a source-clock quality marker. The scheduler admits frames to a fixed-capacity queue. Processing workers own detector/tracker state per camera to preserve ordering. ANPR may use a downstream bounded work queue, keyed by track; its results return with frame and track IDs. Candidate assembly joins rule and plate observations by camera/track/time window, never by plate string alone.

Database and evidence writes run after candidate construction through a bounded persistence queue. A failed write is surfaced as a health error and retried idempotently using event UUID; raw frame handling and queue drops are counted. Graceful shutdown stops admission, drains within a configured deadline, then records undrained work as lost/unfinished diagnostics. UTC RFC 3339 timestamps are stored as text in UTC; local time is a presentation concern. `occurred_at_utc` is the selected capture time, while `processed_at_utc` is processing time. If source capture time is unavailable or untrusted, the system records the receive time and marks that fact rather than fabricating capture precision.

## 3. Technical event lifecycle

`OBSERVED` is transient and not an enforcement status. A candidate is persisted as `PENDING_REVIEW` with immutable technical inputs, model/config version IDs, evidence manifest digest, legal ruleset/version ID, and legal status. Allowed lifecycle transitions are guarded in SQL: `PENDING_REVIEW -> APPROVED | REJECTED | EVIDENCE_INVALID`; a resolved event may transition to `ARCHIVED`. Corrections and decisions are append-only records; original OCR/classification remain unchanged. Any re-assessment creates a new legal assessment snapshot/version, never silently mutates an event's historical legal basis.

## 4. Legal data and verification policy

Legal source records in `docs/legal-source-register.md` are act-level discovery and verification notes, not a legal opinion and not a set of activated offence mappings. Exact articles, paragraphs, penalties, exceptions, and operative dates must be checked against the official full text and any amendment/repeal instruments before a provision row may be marked verified. The Gazette's relationship metadata is useful for change detection, but does not replace review of the full text. Municipal area restrictions require both a verified municipal instrument and operational proof of the actual signed/authorized restriction applicable to the camera zone.

Rules are stored as data in `legal_rule_mappings`, `legal_exceptions`, and `legal_penalties`. A mapping carries jurisdiction, zone/event type, conditions, effective period, legal version, source digest, verification state, and verifier/time. Runtime fails closed: no verified provision means no legal recommendation and no displayed fine. Exceptions are positively checked against verified criteria; absence of a whitelist entry is not proof that no exception exists.

## 5. Database relationships and indexes

`cameras 1—N zones`; `cameras 1—N violation_events`; `zones 1—N violation_events`; `violation_events 1—N evidence_files`; `violation_events 1—N operator_decisions`; `legal_acts 1—N legal_versions 1—N legal_provisions`; rules, exceptions, penalties, and verification log reference the provision/version chain. Each event references the legal version used at assessment time. Text UUIDs are generated by the application with a cryptographically secure UUID implementation; SQLite does not validate UUID syntax itself. Foreign keys are enabled on every connection. `db/schema.sql` includes status constraints, prepared-statement-friendly columns, and indexes for review queue, camera/time, zone/time, evidence lookup, legal lookup, and audit retrieval.

SQLite is a suitable single-node MVP ledger. Use WAL, `busy_timeout`, short transactions, and one serialized writer connection (or a carefully bounded writer pool). Do not use SQLite on a network filesystem for multi-host municipal deployment; migrate the persistence interface to a server RDBMS when there are multiple writers/hosts. Evidence blobs stay on controlled filesystem/object storage, with relative paths and hashes in SQLite.

## 6. Security, privacy, and deployment gates

Before live collection, the deploying authority must document the controller and processor roles, a lawful and specific purpose/legal basis, authority for each camera and enforcement use, data-subject information/rights handling, access roles, retention/deletion schedule, export recipients, incident response, and any required impact assessment or consultation. These are deployment gates, not values inferred from a camera feed. Validate all local provisions and current data-protection requirements with competent Kosovo counsel and the responsible authority.

- RBAC roles: `reviewer` can view assigned cases and propose decisions; `supervisor` may confirm decisions/configuration; `legal_admin` manages versioned references; `auditor` reads logs; `system_admin` manages infrastructure but receives no automatic case access.
- Authenticate via a deployment identity provider; use short-lived sessions, CSRF protection for cookie auth, rate limits, strict request validation, and server-side authorization on every event/artifact route. No default accounts in production.
- Store camera credentials and API secrets only as secret references resolved from an OS/deployment secret store. Never include secret values in JSON, logs, evidence, or source control.
- Encrypt transport and storage according to the deployment threat model; restrict evidence directory permissions, use opaque IDs, prevent path traversal, and log each artifact read/export. Separate operational evidence from aggregate/public exports; exports are privileged and purpose-bound.
- Retention is policy-controlled, with legal hold and auditable deletion. Demo retention values in `app.json` are illustrative and cannot be treated as a legally approved schedule.
- Hashes and append-only application audit rows improve tamper detection. For stronger custody, sign manifests with managed keys and periodically anchor audit digests in a separately controlled system; neither makes the underlying capture inherently authentic.

## 7. Error handling and observability

Errors use typed categories (`CONFIG_INVALID`, `SOURCE_UNAVAILABLE`, `FRAME_DROPPED`, `MODEL_UNAVAILABLE`, `OCR_UNAVAILABLE`, `EVIDENCE_WRITE_FAILED`, `INTEGRITY_FAILED`, `DB_BUSY`, `AUTH_DENIED`, `LEGAL_REFERENCE_UNVERIFIED`). Recoverable source faults trigger bounded exponential reconnect backoff; invalid configuration and missing required production dependencies fail startup. Health metrics include source state, queue depth/drop count, input/processed FPS, per-stage latency, model/version, OCR provider errors, disk/database errors, and evidence verification failures. Logs use correlation/request/event IDs, UTC, and redaction; never log full plates or credentials by default.

## 8. Foundation decisions and risks

| Decision | Rationale / risk |
|---|---|
| C++20 and interface-first modules | Modern value/types and testable boundaries; compiler/library support must be pinned per target image. |
| OpenCV + optional ONNX Runtime/Tesseract | Local CPU path and provider flexibility; model output layouts and package target names vary, so adapters need explicit model metadata and build probes. |
| SQLite + evidence files | Simple edge MVP; single-node writer limits and backup/restore procedures matter. |
| Normalized polygon coordinates | Resolution-independent configuration; calibration must preserve exact image dimensions and reject self-intersecting/degenerate polygons. |
| Representative-point bus occupancy | Avoids brief box-edge hits; calibration point and minimum persistence need field validation and may miss unusual vehicle geometry. |
| Event UUID plus immutable snapshots | Idempotency and historical reproducibility; rules/model/config hashes must be persisted. |
| Verified-only legal output | Prevents invented legal basis; legal source maintenance requires authorized human review and a controlled publication workflow. |
| No automatic fine issue | Keeps technical detection, legal assessment, and authorized decision separate. |

No real-time, recognition accuracy, or legal-validity claim is made by this foundation.

## 9. Build and configuration

Prerequisites for the foundation target: CMake 3.20+, C++20 compiler, SQLite3, OpenSSL Crypto, and nlohmann/json 3.10+. OpenCV 4 is enabled by default. ONNX Runtime and Tesseract are optional, disabled by default until target package configs/adapters are selected. From repository root:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
```

Release: use `-DCMAKE_BUILD_TYPE=Release`. For an environment without OpenCV, use `-DANPR_WITH_OPENCV=OFF`. Phase 1 defines only the `prishtina_foundation` interface dependency target; no executable or processing implementation exists until Phase 2. `config/schema/` contains JSON Schema contracts; startup must validate both schema and semantic constraints (unique IDs, valid simple polygons, finite numbers, camera references, consistent time ranges, and enabled source dependency availability).

## 10. Phase 1 file inventory

- `CMakeLists.txt` — dependency/build options; no processing target.
- `config/app.json`, `config/cameras.json`, `config/zones.json`, `config/anpr.json`, `config/legal_rules.json` — examples without real credentials.
- `config/schema/*.schema.json` — initial JSON Schema contracts.
- `db/schema.sql` — operational/legal schema, indexes, constraints, status trigger.
- `docs/architecture.md` — this architecture, threading, security, error handling, decisions, and build instructions.
- `docs/legal-source-register.md` — official source register and verification boundaries.

Other Phase 1 requests (full camera/anpr schemas, migration policy, systemd/deployment topology) are specified here as contracts and can be made separately versioned artifacts before Phase 2 if needed; this is not a claim that those runtime components are implemented.
