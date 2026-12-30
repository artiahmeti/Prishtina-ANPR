cmake_minimum_required(VERSION 3.20)
project(prishtina_anpr_enforcement_core VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ANPR_WITH_OPENCV "Enable OpenCV image/video integration" ON)
option(ANPR_WITH_ONNXRUNTIME "Enable ONNX Runtime inference integration" OFF)
option(ANPR_WITH_TESSERACT "Enable Tesseract OCR integration" OFF)
option(ANPR_BUILD_TESTS "Build tests when implementation is added" OFF)
option(ANPR_ENABLE_GPU "Enable provider-specific GPU execution when available" OFF)

# Phase 1 deliberately defines the dependency contract only. Processing targets
# are added with their source files in Phase 2 and later.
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

if(ANPR_BUILD_TESTS)
  enable_testing()
  message(STATUS "ANPR_BUILD_TESTS requested; test targets arrive with Phase 2/3 implementations")
endif()

message(STATUS "Configured Phase 1 foundation; no processing executable is defined yet")
