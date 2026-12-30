# Phase 3 — ANPR, evidence, and persistence (work in progress)

This change continues from the Phase 2 implementation already present in the archive. It adds reusable Phase 3 building blocks; it does not claim the full Phase 3 acceptance criteria are complete.

## Added

- `include/prishtina/anpr/ocr_provider.hpp`: provider-neutral OCR contract. OCR adapters must return confidence normalized to `[0,1]`; no engine or weights are bundled.
- `include/prishtina/anpr/plate_recognizer.hpp` and `src/anpr/plate_recognizer.cpp`: configurable regex-profile validation, conservative uppercasing/whitespace removal, top-N observation voting weighted by OCR confidence and sharpness, minimum support, and `UNREADABLE` fail-closed output. It does not guess ambiguous characters.
- `include/prishtina/evidence/evidence_package.hpp` and `src/evidence/evidence_package.cpp`: atomic per-file package writes, SHA-256 digests, generated manifest, and verification. Event IDs and artifact names are constrained to a single path component. Existing event directories are never overwritten.
- `include/prishtina/database/event_store.hpp` and `src/database/event_store.cpp`: SQLite WAL connection, schema initialization, and one transaction for a pending event plus its evidence-file rows.
- Simulation assertions cover plate voting and evidence tamper detection.

## Remaining Phase 3 work

- Plate localization, crop quality checks, image preprocessing, deskew/perspective correction, and concrete OCR adapters.
- Joining plate observations to track history and candidate creation.
- Complete event/evidence repository integration, migration runner, retention controls, and database/audit tests.
- Evidence JSON construction from the domain event and annotation/rendering for the wide scene.
- Build and complete simulation execution in an environment with the declared `nlohmann_json` package installed. On this machine CMake configuration currently stops because that package is missing.

## Integrity limitation

SHA-256 detects differences from the stored manifest. It does not establish who captured the source frame, prove an unbroken trusted-camera chain, or establish legal admissibility. The raw-scene bytes are written as supplied; this component does not create images or annotations.

## API and timestamp notes

SQLite event timestamps are persisted in UTC ISO-8601 with millisecond precision. The schema requires cameras and zones to exist before event insertion. Operator identity, authenticated API workflows, and append-only audit hash chaining are not implemented by this Phase 3 slice.
