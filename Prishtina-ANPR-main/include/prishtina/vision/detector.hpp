#pragma once

#include "prishtina/core/types.hpp"
#include <chrono>
#include <functional>
#include <string>
#include <vector>
#include <memory>

namespace prishtina {

struct InferenceResult {
  std::vector<Detection> detections;
  std::chrono::microseconds latency{};
};

class IDetector {
 public:
  virtual ~IDetector() = default;
  virtual bool initialize(const std::string& model_path, std::string& error) = 0;
  virtual InferenceResult infer(const Frame& frame) = 0;
  virtual std::string model_version() const = 0;
};

// A decoder owns model-specific output layout interpretation and NMS policy.
// The runtime adapter stays independent of YOLO generation/output conventions.
struct RawTensor { std::vector<std::int64_t> shape; std::vector<float> values; };
class IModelOutputDecoder {
 public:
  virtual ~IModelOutputDecoder() = default;
  virtual std::vector<Detection> decode(const std::vector<RawTensor>& outputs,
                                         int image_width, int image_height) const = 0;
};

class YoloV8Decoder final : public IModelOutputDecoder {
 public:
  YoloV8Decoder(std::vector<VehicleClass> class_map, double confidence_threshold,
                double nms_iou_threshold, int network_width, int network_height,
                bool coordinates_normalized = false);
  std::vector<Detection> decode(const std::vector<RawTensor>& outputs,
                                int image_width, int image_height) const override;
 private:
  std::vector<VehicleClass> class_map_;
  double confidence_threshold_;
  double nms_iou_threshold_;
  int network_width_, network_height_;
  bool coordinates_normalized_;
};

#ifdef ANPR_WITH_ONNXRUNTIME
class OnnxRuntimeDetector final : public IDetector {
 public:
  OnnxRuntimeDetector(std::shared_ptr<const IModelOutputDecoder> decoder,
                      std::vector<std::int64_t> input_shape,
                      std::function<std::vector<float>(const Frame&)> input_encoder);
  ~OnnxRuntimeDetector() override;
  bool initialize(const std::string& model_path, std::string& error) override;
  InferenceResult infer(const Frame& frame) override;
  std::string model_version() const override { return version_; }
 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
  std::shared_ptr<const IModelOutputDecoder> decoder_;
  std::vector<std::int64_t> input_shape_;
  std::function<std::vector<float>(const Frame&)> input_encoder_;
  std::string version_;
};
#endif

}  // namespace prishtina
