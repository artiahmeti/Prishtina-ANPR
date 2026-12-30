cmake_minimum_required(VERSION 3.20)
project(prishtina_anpr_enforcement_core VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ANPR_WITH_OPENCV "Enable OpenCV image/video integration" ON)
option(ANPR_WITH_ONNXRUNTIME "Enable ONNX Runtime inference integration" OFF)
option(ANPR_WITH_TESSERACT "Enable Tesseract OCR integration" OFF)
option(ANPR_BUILD_TESTS "Build simulation tests" ON)
option(ANPR_ENABLE_GPU "Enable provider-specific GPU execution when available" OFF)
if(ANPR_ENABLE_GPU AND NOT ANPR_WITH_ONNXRUNTIME)
  message(FATAL_ERROR "ANPR_ENABLE_GPU requires ANPR_WITH_ONNXRUNTIME=ON")
endif()

add_library(prishtina_foundation INTERFACE)
target_compile_features(prishtina_foundation INTERFACE cxx_std_20)

find_package(SQLite3 REQUIRED)
target_link_libraries(prishtina_foundation INTERFACE SQLite::SQLite3)
find_package(OpenSSL REQUIRED COMPONENTS Crypto)
target_link_libraries(prishtina_foundation INTERFACE OpenSSL::Crypto)
find_package(nlohmann_json 3.10 REQUIRED)
target_link_libraries(prishtina_foundation INTERFACE nlohmann_json::nlohmann_json)

if(ANPR_WITH_OPENCV)
  find_package(OpenCV 4 REQUIRED COMPONENTS core imgproc imgcodecs videoio)
  target_include_directories(prishtina_foundation INTERFACE ${OpenCV_INCLUDE_DIRS})
  target_link_libraries(prishtina_foundation INTERFACE ${OpenCV_LIBS})
endif()

if(ANPR_WITH_ONNXRUNTIME)
  find_package(onnxruntime CONFIG REQUIRED)
  target_link_libraries(prishtina_foundation INTERFACE onnxruntime::onnxruntime)
endif()

if(ANPR_WITH_TESSERACT)
  find_package(Tesseract CONFIG REQUIRED)
  target_link_libraries(prishtina_foundation INTERFACE Tesseract::libtesseract)
endif()

add_library(prishtina_core
  src/ingest/video_source.cpp
  src/vision/detector.cpp
  src/vision/tracker.cpp
  src/rules/zone_manager.cpp
  src/rules/violation_engine.cpp
  src/legal/legal_engine.cpp
  src/anpr/plate_recognizer.cpp
  src/evidence/evidence_package.cpp
  src/database/event_store.cpp
)
target_include_directories(prishtina_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(prishtina_core PUBLIC prishtina_foundation)
target_compile_definitions(prishtina_core PUBLIC $<$<BOOL:${ANPR_WITH_OPENCV}>:ANPR_WITH_OPENCV=1>)

if(ANPR_WITH_OPENCV)
  target_sources(prishtina_core PRIVATE src/anpr/plate_pipeline.cpp)
endif()
if(ANPR_WITH_TESSERACT)
  target_sources(prishtina_core PRIVATE src/anpr/tesseract_ocr_provider.cpp)
  target_compile_definitions(prishtina_core PUBLIC ANPR_WITH_TESSERACT=1)
endif()

if(ANPR_WITH_ONNXRUNTIME)
  target_sources(prishtina_core PRIVATE src/vision/onnx_detector.cpp)
  target_compile_definitions(prishtina_core PUBLIC ANPR_WITH_ONNXRUNTIME=1)
  if(ANPR_ENABLE_GPU)
    target_compile_definitions(prishtina_core PRIVATE ANPR_ENABLE_GPU=1)
  endif()
endif()

if(ANPR_BUILD_TESTS)
  enable_testing()
  add_executable(anpr_simulation_tests tests/simulation/core_simulation.cpp)
  target_link_libraries(anpr_simulation_tests PRIVATE prishtina_core)
  add_test(NAME anpr_simulation_tests COMMAND anpr_simulation_tests)
  set_tests_properties(anpr_simulation_tests PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
  find_package(Python3 COMPONENTS Interpreter QUIET)
  if(Python3_Interpreter_FOUND)
    add_test(NAME anpr_review_api_tests
      COMMAND ${Python3_EXECUTABLE} -m unittest discover -s tests/integration -v)
    add_test(NAME anpr_calibration_tests
      COMMAND ${Python3_EXECUTABLE} -m unittest discover -s tests/unit -v)
    set_tests_properties(anpr_review_api_tests anpr_calibration_tests
      PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
  endif()
endif()

message(STATUS "Configured C++ core, ANPR voting/evidence/SQLite modules, and available review/calibration tests")
