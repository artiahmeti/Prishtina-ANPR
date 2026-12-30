#include "prishtina/anpr/plate_pipeline.hpp"

#ifdef ANPR_WITH_OPENCV
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace prishtina {
namespace {
cv::Rect clip(const BoundingBox& box,int width,int height){
  const int left=std::clamp(static_cast<int>(std::floor(box.x)),0,width);
  const int top=std::clamp(static_cast<int>(std::floor(box.y)),0,height);
  const int right=std::clamp(static_cast<int>(std::ceil(box.x+box.width)),0,width);
  const int bottom=std::clamp(static_cast<int>(std::ceil(box.y+box.height)),0,height);
  return {left,top,std::max(0,right-left),std::max(0,bottom-top)};
}
}

std::optional<PlateRegion> ContourPlateDetector::locate(const cv::Mat& image) const {
  if(image.empty()||image.cols<48||image.rows<14)return std::nullopt;
  cv::Mat gray,edges;
  if(image.channels()==1)gray=image;else cv::cvtColor(image,gray,cv::COLOR_BGR2GRAY);
  cv::GaussianBlur(gray,gray,{3,3},0.8);cv::Canny(gray,edges,45,140);
  cv::morphologyEx(edges,edges,cv::MORPH_CLOSE,cv::getStructuringElement(cv::MORPH_RECT,{9,3}));
  std::vector<std::vector<cv::Point>> contours;cv::findContours(edges,contours,cv::RETR_EXTERNAL,cv::CHAIN_APPROX_SIMPLE);
  double best_score=0;std::optional<PlateRegion> best;
  const double image_area=static_cast<double>(image.cols)*image.rows;
  for(const auto& contour:contours){
    const cv::Rect rect=cv::boundingRect(contour);const double ratio=static_cast<double>(rect.width)/std::max(1,rect.height);
    const double area=static_cast<double>(rect.area());
    if(rect.width<48||rect.height<14||ratio<2.0||ratio>6.5||area<image_area*0.002||area>image_area*0.45)continue;
    const double ratio_score=1.0-std::min(1.0,std::abs(ratio-4.0)/3.0);
    const double size_score=std::min(1.0,area/(image_area*0.08));
    const double score=0.65*ratio_score+0.35*size_score;
    if(score>best_score){
      best_score=score;PlateRegion found;found.box={static_cast<double>(rect.x),static_cast<double>(rect.y),static_cast<double>(rect.width),static_cast<double>(rect.height)};found.confidence=score;
      std::vector<cv::Point> approx;cv::approxPolyDP(contour,approx,0.025*cv::arcLength(contour,true),true);
      if(approx.size()==4){
        std::array<cv::Point2f,4> candidate{};for(int i=0;i<4;++i)candidate[i]=cv::Point2f(approx[i]);
        auto sum=[](cv::Point2f p){return p.x+p.y;};auto diff=[](cv::Point2f p){return p.x-p.y;};
        found.corners[0]=*std::min_element(candidate.begin(),candidate.end(),[&](auto a,auto b){return sum(a)<sum(b);});
        found.corners[2]=*std::max_element(candidate.begin(),candidate.end(),[&](auto a,auto b){return sum(a)<sum(b);});
        found.corners[1]=*std::max_element(candidate.begin(),candidate.end(),[&](auto a,auto b){return diff(a)<diff(b);});
        found.corners[3]=*std::min_element(candidate.begin(),candidate.end(),[&](auto a,auto b){return diff(a)<diff(b);});
        found.has_corners=true;
      }
      best=found;
    }
  }
  return best;
}

PlateImageProcessor::PlateImageProcessor(int minimum_width,int minimum_height)
    :minimum_width_(minimum_width),minimum_height_(minimum_height){
  if(minimum_width_<=0||minimum_height_<=0)throw std::invalid_argument("plate crop limits must be positive");
}
ProcessedPlateImage PlateImageProcessor::process(const PlateCrop& crop) const {
  ProcessedPlateImage result;
  if(crop.width<minimum_width_||crop.height<minimum_height_||crop.channels<1||crop.channels>4){result.error="plate crop is too small or has unsupported channels";return result;}
  const std::size_t expected=static_cast<std::size_t>(crop.width)*crop.height*crop.channels;
  if(crop.pixels.size()!=expected){result.error="plate crop byte length does not match dimensions";return result;}
  cv::Mat input(crop.height,crop.width,CV_MAKETYPE(CV_8U,crop.channels),const_cast<std::uint8_t*>(crop.pixels.data()));
  cv::Mat gray;
  if(crop.channels==1)gray=input.clone();
  else if(crop.channels==4)cv::cvtColor(input,gray,cv::COLOR_BGRA2GRAY);
  else cv::cvtColor(input,gray,cv::COLOR_BGR2GRAY);
  cv::Ptr<cv::CLAHE> clahe=cv::createCLAHE(2.0,{8,8});cv::Mat enhanced;clahe->apply(gray,enhanced);
  cv::Mat denoised;cv::bilateralFilter(enhanced,denoised,5,25,25);
  cv::Mat threshold;cv::threshold(denoised,threshold,0,255,cv::THRESH_BINARY_INV|cv::THRESH_OTSU);
  std::vector<cv::Point> foreground;cv::findNonZero(threshold,foreground);
  if(foreground.size()>20){
    const auto rotated=cv::minAreaRect(foreground);double angle=rotated.angle;
    if(rotated.size.width<rotated.size.height)angle+=90.0;
    if(std::abs(angle)>1.0&&std::abs(angle)<35.0){
      const cv::Point2f center(denoised.cols/2.0F,denoised.rows/2.0F);
      const cv::Mat matrix=cv::getRotationMatrix2D(center,angle,1.0);
      cv::warpAffine(denoised,denoised,matrix,denoised.size(),cv::INTER_CUBIC,cv::BORDER_REPLICATE);
    }
  }
  cv::Mat blur;cv::GaussianBlur(denoised,blur,{0,0},1.0);cv::Mat sharpened;
  cv::addWeighted(denoised,1.5,blur,-0.5,0,sharpened);
  cv::Mat laplacian;cv::Laplacian(sharpened,laplacian,CV_64F);cv::Scalar mean,stddev;cv::meanStdDev(laplacian,mean,stddev);
  const double variance=stddev[0]*stddev[0];
  result.sharpness=variance/(variance+400.0);
  result.width=sharpened.cols;result.height=sharpened.rows;
  result.pixels.assign(sharpened.datastart,sharpened.dataend);
  result.usable=result.sharpness>0.02;
  if(!result.usable)result.error="plate crop is too blurred for reliable OCR";
  return result;
}

PlatePipeline::PlatePipeline(std::shared_ptr<const IPlateDetector> detector,
                             std::shared_ptr<OcrProvider> ocr,PlateImageProcessor processor,int crop_padding_pixels)
    :detector_(std::move(detector)),ocr_(std::move(ocr)),processor_(std::move(processor)),crop_padding_pixels_(crop_padding_pixels){
  if(!detector_||!ocr_||crop_padding_pixels_<0)throw std::invalid_argument("plate detector, OCR provider, and valid crop padding are required");
}
std::optional<PlateObservation> PlatePipeline::observe(const Frame& frame,const BoundingBox& vehicle_box) const {
  if(frame.width<=0||frame.height<=0||frame.channels<1||frame.channels>4||
     frame.pixels.size()!=static_cast<std::size_t>(frame.width)*frame.height*frame.channels)return std::nullopt;
  cv::Mat full(frame.height,frame.width,CV_MAKETYPE(CV_8U,frame.channels),const_cast<std::uint8_t*>(frame.pixels.data()));
  cv::Rect vehicle=clip(vehicle_box,frame.width,frame.height);if(vehicle.width<1||vehicle.height<1)return std::nullopt;
  cv::Mat vehicle_crop=full(vehicle);const auto region=detector_->locate(vehicle_crop);if(!region)return std::nullopt;
  const cv::Rect relative=clip(region->box,vehicle_crop.cols,vehicle_crop.rows);if(relative.width<1||relative.height<1)return std::nullopt;
  cv::Mat plate;
  if(region->has_corners){
    const auto& c=region->corners;
    const double width=std::max(cv::norm(c[1]-c[0]),cv::norm(c[2]-c[3]));
    const double height=std::max(cv::norm(c[3]-c[0]),cv::norm(c[2]-c[1]));
    if(width<48||height<14)return std::nullopt;
    const std::array<cv::Point2f,4> destination{{{0,0},{static_cast<float>(width-1),0},{static_cast<float>(width-1),static_cast<float>(height-1)},{0,static_cast<float>(height-1)}}};
    plate=cv::Mat(static_cast<int>(height),static_cast<int>(width),vehicle_crop.type());
    cv::warpPerspective(vehicle_crop,plate,cv::getPerspectiveTransform(c.data(),destination.data()),plate.size(),cv::INTER_CUBIC,cv::BORDER_REPLICATE);
  }else{
    const cv::Rect padded=clip({static_cast<double>(relative.x-crop_padding_pixels_),static_cast<double>(relative.y-crop_padding_pixels_),static_cast<double>(relative.width+2*crop_padding_pixels_),static_cast<double>(relative.height+2*crop_padding_pixels_)},vehicle_crop.cols,vehicle_crop.rows);
    plate=vehicle_crop(padded);
  }
  PlateCrop crop;crop.width=plate.cols;crop.height=plate.rows;crop.channels=plate.channels();
  if(!plate.isContinuous())plate=plate.clone();crop.pixels.assign(plate.datastart,plate.dataend);
  const auto processed=processor_.process(crop);if(!processed.usable)return std::nullopt;
  const auto ocr=ocr_->recognize(processed.pixels,processed.width,processed.height,1);
  return PlateObservation{ocr.text,std::clamp(ocr.confidence,0.0,1.0),processed.sharpness,frame.capture_time_trusted?frame.capture_time_utc:frame.received_time_utc,frame.frame_id};
}
}  // namespace prishtina
#endif
