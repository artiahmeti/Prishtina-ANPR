#pragma once

#include "prishtina/anpr/ocr_provider.hpp"
#include "prishtina/anpr/plate_recognizer.hpp"
#include "prishtina/core/types.hpp"

#ifdef ANPR_WITH_OPENCV
#include <opencv2/core.hpp>
#include <array>
#include <memory>
#include <optional>

namespace prishtina {
struct PlateRegion { BoundingBox box; double confidence{}; std::array<cv::Point2f,4> corners{}; bool has_corners{false}; };
struct PlateCrop { std::vector<std::uint8_t> pixels; int width{}; int height{}; int channels{}; };
struct ProcessedPlateImage { std::vector<std::uint8_t> pixels; int width{}; int height{}; double sharpness{}; bool usable{}; std::string error; };

class IPlateDetector {
 public:
  virtual ~IPlateDetector() = default;
  virtual std::optional<PlateRegion> locate(const cv::Mat& vehicle_crop) const = 0;
};

class ContourPlateDetector final : public IPlateDetector {
 public:
  std::optional<PlateRegion> locate(const cv::Mat& vehicle_crop) const override;
};

class PlateImageProcessor {
 public:
  PlateImageProcessor(int minimum_width = 48, int minimum_height = 14);
  ProcessedPlateImage process(const PlateCrop& crop) const;
 private:
  int minimum_width_;
  int minimum_height_;
};

class PlatePipeline {
 public:
  PlatePipeline(std::shared_ptr<const IPlateDetector> detector,
                std::shared_ptr<OcrProvider> ocr,
                PlateImageProcessor processor = {}, int crop_padding_pixels = 2);
  std::optional<PlateObservation> observe(const Frame& frame, const BoundingBox& vehicle_box) const;
 private:
  std::shared_ptr<const IPlateDetector> detector_;
  std::shared_ptr<OcrProvider> ocr_;
  PlateImageProcessor processor_;
  int crop_padding_pixels_;
};
}  // namespace prishtina
#endif
