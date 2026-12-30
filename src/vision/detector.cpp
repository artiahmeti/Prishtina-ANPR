#include "prishtina/vision/detector.hpp"
#include "prishtina/vision/tracker.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace prishtina {

YoloV8Decoder::YoloV8Decoder(std::vector<VehicleClass> class_map,double confidence,
    double nms,int network_width,int network_height,bool normalized)
    : class_map_(std::move(class_map)),confidence_threshold_(confidence),
      nms_iou_threshold_(nms),network_width_(network_width),network_height_(network_height),
      coordinates_normalized_(normalized) {
  if(class_map_.empty()||confidence<0||confidence>1||nms<0||nms>1||network_width<=0||network_height<=0)
    throw std::invalid_argument("invalid YOLO decoder configuration");
}

std::vector<Detection> YoloV8Decoder::decode(const std::vector<RawTensor>& outputs,
                                               int image_width,int image_height) const {
  if(outputs.empty()||image_width<=0||image_height<=0) return {};
  const RawTensor& tensor=outputs.front();
  const std::size_t features=4+class_map_.size();
  std::vector<std::int64_t> shape=tensor.shape;
  if(shape.size()==3) {
    if(shape[0]!=1) throw std::runtime_error("YOLO decoder supports batch size one");
    shape.erase(shape.begin());
  }
  if(shape.size()!=2) throw std::runtime_error("YOLO output must be a two-dimensional tensor (optionally batched)");
  const bool feature_major=static_cast<std::size_t>(shape[0])==features;
  const bool candidate_major=static_cast<std::size_t>(shape[1])==features;
  if(feature_major==candidate_major) throw std::runtime_error("YOLO output shape does not match configured class count");
  const std::size_t candidates=static_cast<std::size_t>(feature_major?shape[1]:shape[0]);
  if(tensor.values.size()!=features*candidates) throw std::runtime_error("YOLO output storage size does not match shape");
  auto value=[&](std::size_t candidate,std::size_t feature){
    return feature_major?tensor.values[feature*candidates+candidate]:tensor.values[candidate*features+feature];
  };
  const double scale_x=coordinates_normalized_?image_width:static_cast<double>(image_width)/network_width_;
  const double scale_y=coordinates_normalized_?image_height:static_cast<double>(image_height)/network_height_;
  std::vector<Detection> decoded;
  for(std::size_t i=0;i<candidates;++i) {
    std::size_t best_class=0; double confidence=-1;
    for(std::size_t c=0;c<class_map_.size();++c) if(value(i,c+4)>confidence){confidence=value(i,c+4);best_class=c;}
    if(confidence<confidence_threshold_||class_map_[best_class]==VehicleClass::Unknown) continue;
    const double cx=value(i,0)*scale_x,cy=value(i,1)*scale_y;
    const double width=value(i,2)*scale_x,height=value(i,3)*scale_y;
    if(width<=0||height<=0||!std::isfinite(cx+cy+width+height+confidence)) continue;
    const double left=std::clamp(cx-width/2,0.0,static_cast<double>(image_width));
    const double top=std::clamp(cy-height/2,0.0,static_cast<double>(image_height));
    const double right=std::clamp(cx+width/2,0.0,static_cast<double>(image_width));
    const double bottom=std::clamp(cy+height/2,0.0,static_cast<double>(image_height));
    if(right<=left||bottom<=top) continue;
    BoundingBox box{left,top,right-left,bottom-top};
    decoded.push_back({box,class_map_[best_class],confidence,{}});
  }
  std::sort(decoded.begin(),decoded.end(),[](const Detection& a,const Detection& b){return a.confidence>b.confidence;});
  std::vector<Detection> kept;
  for(auto& candidate:decoded) {
    bool suppressed=false;
    for(const auto& previous:kept) if(previous.vehicle_class==candidate.vehicle_class&&
       intersection_over_union(previous.box,candidate.box)>nms_iou_threshold_){suppressed=true;break;}
    if(!suppressed) kept.push_back(std::move(candidate));
  }
  return kept;
}

}  // namespace prishtina
