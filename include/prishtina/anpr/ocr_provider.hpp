#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace prishtina {
struct OcrResult { std::string text; double confidence{}; };
class OcrProvider {
 public:
  virtual ~OcrProvider() = default;
  virtual OcrResult recognize(const std::vector<std::uint8_t>& encoded_image,
                              int width, int height, int channels) = 0;
  virtual std::string name() const = 0;
};
}  // namespace prishtina
