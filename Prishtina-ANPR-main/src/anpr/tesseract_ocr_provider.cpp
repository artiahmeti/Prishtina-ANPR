#include "prishtina/anpr/tesseract_ocr_provider.hpp"

#ifdef ANPR_WITH_TESSERACT
#include <algorithm>
#include <stdexcept>

namespace prishtina {
TesseractOcrProvider::TesseractOcrProvider(const std::string& language,const std::string& data_path)
    :api_(std::make_unique<tesseract::TessBaseAPI>()){
  if(api_->Init(data_path.empty()?nullptr:data_path.c_str(),language.c_str(),tesseract::OEM_LSTM_ONLY)!=0)
    throw std::runtime_error("Tesseract OCR initialization failed");
  api_->SetPageSegMode(tesseract::PSM_SINGLE_LINE);
  api_->SetVariable("tessedit_char_whitelist","ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-");
}
OcrResult TesseractOcrProvider::recognize(const std::vector<std::uint8_t>& pixels,int width,int height,int channels){
  if(width<=0||height<=0||(channels!=1&&channels!=3)||pixels.size()!=static_cast<std::size_t>(width)*height*channels)return {};
  api_->SetImage(pixels.data(),width,height,channels,width*channels);
  char* raw=api_->GetUTF8Text();
  if(!raw)return {};
  std::string text(raw);delete[] raw;
  std::replace(text.begin(),text.end(),'\n',' ');
  const int confidence=api_->MeanTextConf();
  api_->Clear();
  return {std::move(text),std::clamp(confidence/100.0,0.0,1.0)};
}
}  // namespace prishtina
#endif
