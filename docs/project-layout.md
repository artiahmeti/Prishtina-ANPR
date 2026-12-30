# Project layout

Phase 1 established the directory and configuration contracts. Phase 2 has added the C++ ingest, detector/tracker, rules, and legal-interface implementation plus deterministic simulations.

```text
.
├── CMakeLists.txt
├── cmake/                         # dependency probes and toolchain presets
├── config/
│   ├── app.json
│   ├── cameras.json
│   ├── zones.json
│   ├── anpr.json
│   ├── legal_rules.json
│   └── schema/                    # JSON Schema contracts
├── db/
│   ├── schema.sql
│   └── migrations/
├── docs/
│   ├── architecture.md
│   ├── legal-source-register.md
│   └── project-layout.md
├── include/prishtina/
│   ├── core/                      # IDs, time, errors, configuration contracts
│   ├── ingest/                    # VideoSource, scheduler and bounded queue APIs
│   ├── vision/                    # detector and tracker interfaces
│   ├── rules/                     # zone geometry and technical rule APIs
│   ├── legal/                     # legal assessment/version contracts
│   ├── anpr/                      # plate/OCR interfaces
│   ├── evidence/                  # package/hash interfaces
│   ├── db/                        # persistence interfaces
│   └── api/                       # REST/auth boundary contracts
├── src/
│   ├── core/ ingest/ vision/ rules/
│   ├── legal/ anpr/ evidence/ db/ api/
├── operator_ui/                   # static HTML/CSS/JS dashboard (Phase 4)
├── tools/                         # calibration and profiling utilities
├── tests/
│   ├── unit/
│   ├── integration/
│   └── simulation/
└── data/                          # runtime-only; never commit real evidence
    ├── evidence/
    └── logs/
```

CMake contains `prishtina_foundation` and the Phase 2 `prishtina_core` target. Phase 3 adds ANPR/evidence/database; Phase 4 adds the REST API, calibration tool, and dashboard. Build outputs belong under `build/`; runtime data is excluded from source control.

## Dependency contract

Required: CMake >= 3.20, C++20 compiler, SQLite3, OpenSSL Crypto, nlohmann/json >= 3.10. OpenCV 4 is enabled by default and can be disabled for a dependency-light configure with `-DANPR_WITH_OPENCV=OFF`. ONNX Runtime and Tesseract are optional CMake package integrations (`ANPR_WITH_ONNXRUNTIME`, `ANPR_WITH_TESSERACT`), disabled until adapter/provider selection. GPU execution remains provider-specific and off by default. Avoid downloading dependencies at configure time; pin and supply packages through the target OS package manager, vcpkg/Conan manifest, or a controlled sysroot in a deployment build.
