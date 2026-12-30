#pragma once

#include "prishtina/anpr/ocr_provider.hpp"

#ifdef ANPR_WITH_TESSERACT
#include <tesseract/baseapi.h>
#include <memory>

namespace prishtina {
class TesseractOcrProvider final : public OcrProvider {
 public:
  explicit TesseractOcrProvider(const std::string& language = "eng", const std::string& data_path = {});
  OcrResult recognize(const std::vector<std::uint8_t>& pixels,int width,int height,int channels) override;
  std::string name() const override { return "tesseract"; }
 private:
  std::unique_ptr<tesseract::TessBaseAPI> api_;
};
}  // namespace prishtina
#endif
