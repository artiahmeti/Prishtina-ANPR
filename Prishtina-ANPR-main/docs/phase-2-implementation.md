# Phase 2 — C++ core implementation

Phase 2 adds the C++ core source and deterministic simulation suite. It does not implement ANPR, evidence package writing, SQLite event persistence, REST API, or the operator UI; those remain later phases.

## Implemented contracts

- `src/ingest/`: OpenCV-backed local file and RTSP readers, RTSP retry with capped exponential delay, frame metadata, a frame scheduler, and bounded drop-oldest queue. If OpenCV is disabled, source objects return unavailable while simulation and rules still compile.
- `src/vision/`: model-independent detector interface, YOLOv8 tensor decoder with configurable confidence threshold/NMS/class map, optional ONNX Runtime session adapter with pluggable preprocessing and output decoder, and greedy IOU tracking with stable IDs, class compatibility, confidence, bounded history, and missing-frame tolerance.
- `src/rules/`: validated simple polygon geometry, normalized-coordinate zone JSON loading, zone lookup, plate normalization and time/zone/class whitelist, stationary no-parking candidate generation, and persistent bus-lane occupancy candidates. The bus-lane representative point is the lower-center of the box (a ground-contact proxy); brief box-edge intersections do not count. Bus/public-transport exceptions are not hardcoded; only explicit valid whitelist entries suppress technical candidates.
- `src/legal/`: external JSON legal mapping interface that fails closed when no mapping is verified. Fine display is permitted only for a mapping whose fine status is `VERIFIED` and has a value. All emitted candidates begin `LEGAL_REFERENCE_UNVERIFIED`; a verified potential basis still remains subject to human review.
- `tests/simulation/core_simulation.cpp`: deterministic no-model simulation for geometry, YOLO decode/NMS, IOU tracking and temporary loss, bounded queue, no-parking dwell/movement/re-entry/deduplication, bus-lane persistence, whitelist class/zone/validity, authorized bus suppression, and unverified legal mapping.

## Build and run

Required packages are CMake >= 3.20, C++20, SQLite3, OpenSSL Crypto, and nlohmann/json >= 3.10. OpenCV 4 is on by default for the video adapters. ONNX Runtime is optional and disabled by default; model weights and GPU support are not needed for the simulation suite.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DANPR_WITH_OPENCV=OFF
cmake --build build
ctest --test-dir build --output-on-failure
```

For local RTSP/file capture, configure with `-DANPR_WITH_OPENCV=ON` and provide OpenCV 4. For CPU ONNX inference, also pass `-DANPR_WITH_ONNXRUNTIME=ON`. `ANPR_ENABLE_GPU=ON` requires an ONNX Runtime build with CUDA provider support. The ONNX adapter expects the caller to supply a model-specific input encoder and decoder; this avoids claiming all YOLO export layouts are interchangeable.

The decoder's configured network dimensions and the input encoder's resize/letterbox transform must agree. This initial adapter scales model coordinates to frame coordinates and does not reverse letterbox padding; callers should either configure non-letterboxed resizing or provide a decoder that reverses the exact preprocessing transform.

## Test scenarios and expected results

The simulation executable uses fixed timestamps and synthetic detections. It checks that short stationary time emits nothing, threshold-crossing stationary time emits one technical candidate, movement resets dwell, leaving resets zone occupancy, brief bus-lane contact is ignored, sustained presence yields one candidate, an explicit class/zone/time whitelist suppresses a candidate, and absent legal verification never yields a fine. There is no hardware/model accuracy or throughput claim.

## Known Phase 2 boundaries

- The REST/API and operator decision workflow do not exist yet; human review is still a required later control.
- Plate recognition does not yet populate `TrackedVehicle::recognized_plate`; whitelist unit/simulation paths use deterministic synthetic plate values until Phase 3 joins OCR observations.
- Camera timestamp APIs currently mark received-time fallback as untrusted; vendor-specific capture timestamps need camera adapters.
- RTSP retry is performed on successive `read()` calls. The owning capture loop must keep polling and must stop polling during shutdown.
- IOU matching is lightweight and can switch identities in crowded scenes; field validation may justify Kalman/ByteTrack-style association.
- No authorization, real deployment, offence, fine, or evidentiary admissibility claim is made by this code.
