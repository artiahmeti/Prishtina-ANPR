# Project layout and implementation status

The repository contains a C++20 processing core, optional OpenCV/ONNX/Tesseract integrations, SQLite event/evidence persistence, a Python review API, a static review dashboard, calibration/configuration tools, and tests. The modules are not yet assembled into a production camera-to-enforcement service.

```text
.
├── CMakeLists.txt
├── config/                    # app, camera, zone, ANPR and legal data + schemas
├── db/                        # SQLite schema and initial migration
├── docs/                      # architecture, legal source register, phase notes
├── include/prishtina/         # domain and provider interfaces
├── src/                       # ingest, vision, rules, legal, ANPR, evidence, database
├── operator_ui/               # static human review dashboard
├── tools/                     # API, token creation, calibration, config validation
└── tests/                     # C++ simulation and Python unit/integration tests
```

The `prishtina_core` library builds the C++ components. OpenCV-specific plate localization and image processing are included only when `ANPR_WITH_OPENCV=ON`; Tesseract and ONNX adapters are separately optional. The Python review API is `tools/review_server.py`, and it uses the same SQLite schema. There is no executable that currently connects live video capture through detection, tracking, rule evaluation, OCR, evidence creation, and event persistence.

## Build requirements

Required: CMake 3.20+, C++20, SQLite3, OpenSSL Crypto, and nlohmann/json >= 3.10. OpenCV 4 is enabled by default. Python 3 supports tools and tests. ONNX Runtime and Tesseract are optional integrations. No model weights are bundled. Configure and build with:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

## Runtime boundaries

Runtime evidence and database files belong outside source control. Camera passwords, operator tokens, and deployment secrets must be injected through a secret manager/environment configuration. The example legal ruleset intentionally contains no verified mappings; the engine fails closed without them. Current API deployment guidance and environmental limitations are documented in the README and phase notes.
