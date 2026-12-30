# PRISHTINA-ANPR

### Intelligent Traffic Monitoring & Automated Number Plate Recognition

<p align="center">
  A Kosovo-focused Intelligent Transportation System (ITS) designed to detect potential traffic violations, recognize vehicle registration plates, and support evidence-based human review.
</p>

<p align="center">
  <img src="https://img.shields.io/badge/C%2B%2B-17%2F20-00599C?style=flat-square&logo=cplusplus&logoColor=white" />
  <img src="https://img.shields.io/badge/OpenCV-4.x-5C3EE8?style=flat-square&logo=opencv&logoColor=white" />
  <img src="https://img.shields.io/badge/ONNX-Runtime-005CED?style=flat-square" />
  <img src="https://img.shields.io/badge/CMake-Build%20System-064F8C?style=flat-square&logo=cmake&logoColor=white" />
  <img src="https://img.shields.io/badge/SQLite-Database-003B57?style=flat-square&logo=sqlite&logoColor=white" />
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Status-Foundation%20Complete-success?style=flat-square" />
  <img src="https://img.shields.io/badge/Project-MVP%20in%20Development-orange?style=flat-square" />
  <img src="https://img.shields.io/badge/Platform-Kosovo-244AA5?style=flat-square" />
</p>

---

## Overview

**PRISHTINA-ANPR** is a modular traffic monitoring platform designed for the Republic of Kosovo, initially targeting Prishtina.

The project combines computer vision, vehicle tracking, Automatic Number Plate Recognition (ANPR), configurable traffic rules, legal compliance assessment, and digital evidence management into a unified architecture.

Its goal is to provide a scalable foundation for intelligent traffic monitoring, supporting future deployment across multiple cameras, intersections, and municipalities.

## Key Features

The platform is being developed around the following capabilities:

| Component | Description |
|---|---|
| Vehicle Detection | Identification of cars, buses, trucks, and motorcycles. |
| Multi-Object Tracking | Persistent vehicle tracking across video frames. |
| ANPR / ALPR | Recognition of Kosovo and European registration plates. |
| No-Parking Detection | Detection of potentially unauthorized stationary vehicles. |
| Bus-Lane Monitoring | Identification of potentially unauthorized bus-lane occupancy. |
| Zone Management | Configurable polygon-based traffic restrictions. |
| Legal Compliance | Mapping technical events to verified Kosovo legislation. |
| Evidence Management | Structured evidence packages with SHA-256 integrity verification. |
| Operator Dashboard | Human review, OCR correction, approval, and rejection workflows. |

The repository contains partial implementations for these components. See the status and limitations below; no production deployment or recognition-accuracy claim is made.

## Architecture

The system follows a modular processing pipeline:

```text
       VIDEO SOURCES
       RTSP / MP4 / AVI
              |
              v
       VIDEO INGESTION
              |
              v
      COMPUTER VISION
       YOLO / ONNX
              |
              v
     MULTI-OBJECT TRACKING
              |
              v
        ZONE MANAGER
              |
              v
       VIOLATION ENGINE
         /         \
        v           v
   NO-PARKING    BUS-LANE
        \           /
         v         v
          ANPR / OCR
              |
              v
       TECHNICAL EVENT
          /       \
         v         v
   LEGAL ENGINE  EVIDENCE
         \         /
          v       v
        SQLITE DATABASE
              |
              v
           REST API
              |
              v
      OPERATOR DASHBOARD
              |
              v
        HUMAN REVIEW
```

### Core Engineering Principle

The platform separates:

- **Detection:** What does the camera observe?
- **Classification:** What potential traffic-rule event occurred?
- **Legal assessment:** Which verified legal provisions may apply?
- **Enforcement decision:** What does an authorized human reviewer decide?

Computer vision confidence is never treated as legal certainty. No automated fine issuance is performed.

## Technology Stack

**Backend & Systems Engineering**
- C++20
- CMake
- SQLite
- nlohmann/json
- OpenSSL

**Computer Vision & AI**
- OpenCV 4.x
- ONNX Runtime
- YOLO-compatible object detection
- SORT / Kalman filtering

**ANPR & OCR**
- Tesseract OCR
- ONNX-based OCR
- CRNN-compatible recognition
- Multi-frame recognition and weighted voting

**Operator Interface**
- HTML5
- CSS3
- Vanilla JavaScript
- REST API
- JSON

**Supporting Tools**
- Python
- OpenCV Python
- JSON configuration

## Project Structure

```text
Prishtina-ANPR/
│
├── cmake/
├── config/
│   └── schema/
│
├── db/
│   ├── schema.sql
│   └── migrations/
│
├── docs/
│   ├── architecture.md
│   ├── project-layout.md
│   └── legal-source-register.md
│
├── include/
├── src/
│   ├── core/
│   ├── ingest/
│   ├── vision/
│   ├── tracking/
│   ├── rules/
│   ├── legal/
│   ├── anpr/
│   ├── evidence/
│   ├── database/
│   └── api/
│
├── operator_ui/
├── tools/
├── tests/
│   ├── unit/
│   ├── integration/
│   └── simulation/
│
├── data/
├── CMakeLists.txt
└── README.md
```

## Kosovo Legal Compliance

A dedicated legal engine is being designed around the legislation of the Republic of Kosovo.

Initial legal research includes:

- [Law No. 08/L-186 — Road Traffic Rules](https://gzk.rks-gov.net/ActDocumentDetail.aspx?ActID=87975)
- [Law No. 06/L-082 — Protection of Personal Data](https://gzk.rks-gov.net/ActDetail.aspx?ActID=18616&langid=2)
- [Prishtina Parking Regulation](https://gzk.rks-gov.net/ActDetail.aspx?ActID=127287)

**Official source:** [Kosovo Official Gazette](https://gzk.rks-gov.net/)

Legal references must be verified against official publications, including applicable amendments and effective dates. Unverified provisions cannot support enforcement recommendations.

Real-world deployment requires appropriate legal authorization, a valid data-processing basis, and privacy safeguards.

## Current implementation and build

| Area | Current state |
|---|---|
| Phase 1 foundation | Configuration examples/schemas, SQLite schema and migration, core interfaces, legal source register. |
| Phase 2 core | C++ video source, detector interface/optional ONNX adapter, tracker, zones and technical violation rules, legal assessment engine. |
| Phase 3 | Bounded multi-frame plate voting, optional OpenCV localization/preprocessing, OCR provider interface and optional Tesseract adapter, hashed evidence package, SQLite event/audit persistence. Not wired into one live camera-to-event executable. |
| Phase 4 | Python review API, static operator dashboard, calibration utility, config validator, and Python tests. |

The project is a review-core prototype, not a production enforcement system. It has no included model weights, no validated local OCR/detector performance, no verified offence mappings, and no deployment-ready identity provider, retention scheduler, or operational key management. Review actions are human-entered and remain subject to the deploying authority's procedures.

### Dependencies and build

Required: CMake 3.20+, C++20 compiler, SQLite3, OpenSSL Crypto, and nlohmann/json 3.10+. OpenCV 4 is enabled by default. Tesseract and ONNX Runtime are optional. Python 3 is used for the API, calibration and tests.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

For a dependency-light build without OpenCV, pass `-DANPR_WITH_OPENCV=OFF`. CMake still requires nlohmann/json. Runtime API example:

```sh
python3 tools/create_operator_token.py --role supervisor
# Configure ANPR_API_TOKENS_JSON with the emitted digest mapping, then:
python3 tools/review_server.py --db data/anpr.db --evidence-root data/evidence
```

The API binds to loopback by default. Exposing it requires an explicitly configured TLS-terminating deployment and a security review. The sample configuration contains no credentials and no verified legal rules.

## Engineering Principles

- Modular and maintainable architecture.
- Configurable camera and zone management.
- Bounded resource usage.
- Reliable tracking and event generation.
- Versioned legal references.
- Cryptographically verifiable evidence.
- Privacy-aware data management.
- Human-supervised enforcement decisions.
- Automated testing and measurable performance.

## Validation status

Python unit and API tests cover calibration geometry/config validation, API authentication, review decisions, evidence validation, and audit-chain verification. C++ smoke checks have covered the ANPR vote, evidence package, SQLite schema and event insert paths. The full CMake build and C++ simulation could not be completed in the current environment because `nlohmann_json >= 3.10` is not installed; OpenCV is also absent, so the OpenCV-specific pipeline and optional OCR adapter are not compiled here. See `docs/phase-3-implementation.md` for concrete limitations and `docs/legal-source-register.md` for legal verification status.

## Author

**Arti Ahmeti**

Computer and Software Engineering  
University of Prishtina — FIEK

GitHub: [@artiahmeti](https://github.com/artiahmeti)

---

<p align="center">
  <strong>PRISHTINA-ANPR</strong><br/>
  Engineering a smarter foundation for intelligent traffic monitoring in Kosovo.
</p>
