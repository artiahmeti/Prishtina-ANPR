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

*These are target capabilities; not all components have been implemented yet.*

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
- C++17 / C++20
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

## Development Roadmap

Development is organized into four phases:

| Phase | Scope | Status |
|---|---|---|
| 01 | Architecture, configurations, database and legal foundation | <img src="https://img.shields.io/badge/Prepared-success?style=flat-square" /> |
| 02 | C++ core, video ingestion, detection, tracking and rules | Implemented; local build depends on listed system packages |
| 03 | ANPR, OCR, evidence generation and database integration | In progress: plate voting, OCR interface, evidence hashing/package writer, and SQLite event persistence |
| 04 | Calibration tools, REST API and operator dashboard | <img src="https://img.shields.io/badge/Planned-lightgrey?style=flat-square" /> |

## Getting Started

### Clone the repository

```bash
git clone https://github.com/artiahmeti/Prishtina-ANPR.git

cd Prishtina-ANPR
```

### Development Requirements

- C++17 / C++20 compiler
- CMake 3.20+
- OpenCV 4.x
- SQLite3
- nlohmann/json
- OpenSSL
- ONNX Runtime (for inference functionality)

Build instructions will be finalized as the C++ core and dependency integration are implemented.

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

## Project Status

<details>
<summary><strong>Current implementation status</strong></summary>

**Phase 1 — Foundation prepared; Phase 2 — Core implemented**

- System architecture.
- Project structure.
- CMake dependency contract.
- Example configurations and JSON schemas.
- SQLite schema and initial migration.
- Legal source register.
- Initial engineering documentation.

Phase 2 includes the C++ processing engine and deterministic simulation environment. Phase 3 has started with recognition voting, a provider contract, evidence package integrity, and SQLite event persistence. Phase 3 still needs image localization/preprocessing/concrete OCR adapters and end-to-end tests. Phase 4 (calibration, authenticated REST API, dashboard, and exports) remains unimplemented.

The project is not yet an operational traffic monitoring or enforcement application. Planned capabilities will be marked as implemented only after development and testing.

</details>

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
