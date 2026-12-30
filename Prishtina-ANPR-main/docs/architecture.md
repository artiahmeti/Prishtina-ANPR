# Prishtina ANPR enforcement core architecture

**Current status:** a multi-phase prototype with implemented C++ modules and a Python human-review API/UI. It is not an end-to-end production camera service, and it does not make legal findings or issue fines.

## Data flow and boundaries

```mermaid
flowchart LR
  C[RTSP / file / synthetic source] --> I[Video source]
  I --> D[Detector provider]
  D --> T[Tracker]
  T --> Z[Zones and technical rules]
  T --> A[ANPR provider pipeline]
  Z --> E[Candidate assembly — integration pending]
  A --> E
  E --> L[Verified-only legal assessment]
  E --> P[Evidence package]
  L --> DB[(SQLite event store)]
  P --> DB
  DB --> API[Authenticated Python review API]
  API --> UI[Operator dashboard]
```

Ingest, detection/tracking, rule evaluation, legal assessment, ANPR, evidence, and persistence are separate C++ modules. OpenCV plate processing and ONNX/Tesseract providers are optional build integrations. The Python API serves an operator dashboard and validates evidence before decisions. A production orchestration executable connecting all processing stages remains unfinished.

- Technical thresholds emit candidate facts only; they do not establish an offence.
- ANPR preserves observations and requires sufficient support. Unreadable results are not guessed.
- Only mappings with exact official source identity, verification, and effective dates can produce a potential legal basis. The checked sample ruleset has no such mappings.
- Human reviewers provide a decision and reason through an authenticated API. No fine is automatically issued.
- Evidence hashes detect changes against the referenced manifest, but do not establish camera authenticity or chain of custody before ingestion.

## Persistence and review API

SQLite is configured for WAL and short transactions. Event insertion, evidence-file rows, and initial audit record share a transaction. The API uses prepared SQL, role-based bearer tokens, evidence path/hash checks, audit hash chaining, correction/decision records, and bounded exports. It binds to loopback unless an explicit TLS-terminator deployment setting is provided. This is a single-node prototype; use a server database and managed identity/secrets for multi-host deployment.

## Legal and privacy gates

`docs/legal-source-register.md` records Gazette source-level findings. It is not legal advice and does not activate offence mappings. Exact provisions, amendment chains, competence, exceptions, penalties, effective intervals, signage, and zone authority require authorized legal and operational verification.

Before live collection, the deploying authority must establish its lawful purpose and basis, camera authority, notice and rights process, retention/deletion schedule, access controls, export recipients, incident response, and any required impact assessment. These are deployment prerequisites, not facts inferred by the software.

## Known engineering gaps

There is no complete live orchestration path or trained plate detector/model bundle. Evidence rendering and typed metadata generation remain caller responsibilities. Retention, backup/restore, production identity integration, operational monitoring, signed manifests, and deployment automation remain to be implemented. Full CMake validation is currently blocked by missing nlohmann/json; OpenCV-specific code is also uncompiled in this environment.
