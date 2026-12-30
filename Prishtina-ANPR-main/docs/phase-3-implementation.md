# Phase 3 — ANPR, evidence, and persistence

## Implemented components

- Provider-neutral OCR interface, plus an optional Tesseract implementation (not built unless enabled).
- Multi-frame plate observation store with bounded top-N quality retention, replacement of duplicate frame observations only when quality improves, conservative normalization, profile validation, and weighted voting. Ambiguous characters are not guessed; low-support cases return `UNREADABLE`.
- Optional OpenCV plate pipeline with a contour-based fallback detector interface, crop bounds checks, perspective rectification when quadrilateral corners are available, contrast enhancement, denoising, deskew, sharpening, and a sharpness score.
- Evidence package writer that requires raw scene, wide scene, vehicle crop, and plate crop; it writes files atomically and emits per-file SHA-256 hashes and lengths in a manifest. Verification now checks event identity, hash algorithm, names, regular-file status, hashes, and lengths.
- SQLite event store with WAL, schema initialization, event/evidence rows, legal reference persistence, and an initial audit record in one transaction.

## Remaining Phase 3 work

- No end-to-end runtime currently joins live detections and tracks to OCR results, rule candidates, evidence rendering, and event-store writes.
- The contour detector is a heuristic fallback, not a trained plate detector. No weights, Kosovo-specific OCR model, or representative accuracy benchmark is included.
- Evidence artifacts are supplied by the caller; this module does not itself annotate frames or create vehicle/plate crops. Metadata JSON is also supplied by the caller.
- No retention/deletion worker, backup/restore workflow, formal migration runner, production database service, or C++ database integration suite is present.
- OpenCV and Tesseract branches cannot be validated in environments without those dependencies.

## Integrity boundary

SHA-256 detects byte changes relative to the manifest. It does not establish camera authenticity or protect a manifest if an attacker can rewrite both it and all evidence. The database stores the manifest digest as an independent event reference; deployments need controlled write permissions and stronger signing/anchoring for higher assurance. Hashes do not determine legal admissibility.

## Build limitation found during this audit

The current environment lacks `nlohmann_json >= 3.10`, so CMake configuration stops before compiling the complete C++ target. OpenCV is also unavailable. Direct warning-enabled syntax checks and a standalone smoke executable covered the non-OpenCV modules, but they do not replace the full build and simulation suite.
