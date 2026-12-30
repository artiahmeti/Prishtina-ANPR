#include "prishtina/vision/detector.hpp"

#include <onnxruntime_cxx_api.h>
#include <chrono>
#include <stdexcept>

namespace prishtina {

struct OnnxRuntimeDetector::Impl {
  Ort::Env environment{ORT_LOGGING_LEVEL_WARNING,"prishtina-anpr"};
  Ort::SessionOptions options;
  std::unique_ptr<Ort::Session> session;
  std::string input_name;
  std::vector<std::string> output_names;
};

OnnxRuntimeDetector::OnnxRuntimeDetector(std::shared_ptr<const IModelOutputDecoder> decoder,
    std::vector<std::int64_t> input_shape,
    std::function<std::vector<float>(const Frame&)> encoder)
    : impl_(std::make_unique<Impl>()),decoder_(std::move(decoder)),
      input_shape_(std::move(input_shape)),input_encoder_(std::move(encoder)) {
  if(!decoder_||!input_encoder_||input_shape_.empty()) throw std::invalid_argument("ONNX decoder, input encoder, and shape are required");
}
OnnxRuntimeDetector::~OnnxRuntimeDetector()=default;
bool OnnxRuntimeDetector::initialize(const std::string& path,std::string& error) {
  try {
    impl_->options.SetIntraOpNumThreads(1);
    impl_->options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
#ifdef ANPR_ENABLE_GPU
    impl_->options.AppendExecutionProvider_CUDA(0);
#endif
    impl_->session=std::make_unique<Ort::Session>(impl_->environment,path.c_str(),impl_->options);
    if(impl_->session->GetInputCount()!=1||impl_->session->GetOutputCount()==0) {
      error="model must expose one input and at least one output"; impl_->session.reset(); return false;
    }
    Ort::AllocatorWithDefaultOptions allocator;
    auto input=impl_->session->GetInputNameAllocated(0,allocator); impl_->input_name=input.get();
    impl_->output_names.clear();
    for(std::size_t i=0;i<impl_->session->GetOutputCount();++i) {
      auto name=impl_->session->GetOutputNameAllocated(i,allocator); impl_->output_names.emplace_back(name.get());
    }
    auto metadata=impl_->session->GetModelMetadata();
    auto model_version=metadata.LookupCustomMetadataMapAllocated("version",allocator);
    version_=model_version?model_version.get():path;
    error.clear(); return true;
  } catch(const std::exception& ex) {impl_->session.reset();error=ex.what();return false;}
}
InferenceResult OnnxRuntimeDetector::infer(const Frame& frame) {
  if(!impl_->session) throw std::runtime_error("ONNX detector is not initialized");
  const auto start=std::chrono::steady_clock::now();
  const auto input_values=input_encoder_(frame);
  std::size_t expected=1; for(const auto dim:input_shape_) {
    if(dim<=0) throw std::runtime_error("input_shape must contain fixed positive dimensions");
    expected*=static_cast<std::size_t>(dim);
  }
  if(input_values.size()!=expected) throw std::runtime_error("encoded ONNX input size does not match configured tensor shape");
  Ort::MemoryInfo memory=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
  auto tensor=Ort::Value::CreateTensor<float>(memory,const_cast<float*>(input_values.data()),input_values.size(),
                                               input_shape_.data(),input_shape_.size());
  const char* input_name=impl_->input_name.c_str();
  std::vector<const char*> output_names; output_names.reserve(impl_->output_names.size());
  for(const auto& name:impl_->output_names) output_names.push_back(name.c_str());
  auto outputs=impl_->session->Run(Ort::RunOptions{nullptr},&input_name,&tensor,1,
                                   output_names.data(),output_names.size());
  std::vector<RawTensor> raw; raw.reserve(outputs.size());
  for(auto& output:outputs) {
    if(!output.IsTensor()) throw std::runtime_error("ONNX model output is not a tensor");
    const auto info=output.GetTensorTypeAndShapeInfo();
    if(info.GetElementType()!=ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT) throw std::runtime_error("ONNX output tensor must be float32");
    RawTensor item; item.shape=info.GetShape();
    const auto count=info.GetElementCount(); const float* values=output.GetTensorData<float>();
    item.values.assign(values,values+count); raw.push_back(std::move(item));
  }
  InferenceResult result; result.detections=decoder_->decode(raw,frame.width,frame.height);
  result.latency=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start);
  return result;
}

}  // namespace prishtina
