#include "prishtina/ingest/video_source.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

#ifdef ANPR_WITH_OPENCV
#include <opencv2/videoio.hpp>
#endif

namespace prishtina {

FrameQueue::FrameQueue(std::size_t capacity) : capacity_(capacity) {
  if (capacity_ == 0) throw std::invalid_argument("FrameQueue capacity must be positive");
}
bool FrameQueue::push(Frame frame) {
  std::lock_guard lock(mutex_);
  if (closed_) return false;
  if (frames_.size() == capacity_) { frames_.pop_front(); ++dropped_; }
  frames_.push_back(std::move(frame));
  available_.notify_one();
  return true;
}
std::optional<Frame> FrameQueue::pop() {
  std::unique_lock lock(mutex_);
  available_.wait(lock, [this] { return closed_ || !frames_.empty(); });
  if (frames_.empty()) return std::nullopt;
  Frame frame = std::move(frames_.front());
  frames_.pop_front();
  return frame;
}
void FrameQueue::close() { std::lock_guard lock(mutex_); closed_ = true; available_.notify_all(); }
std::size_t FrameQueue::size() const { std::lock_guard lock(mutex_); return frames_.size(); }
std::uint64_t FrameQueue::dropped_frames() const { std::lock_guard lock(mutex_); return dropped_; }

struct FileVideoSource::Impl {
  std::string camera_id, path;
  bool loop{false};
  std::uint64_t frame_id{0};
  bool opened{false};
#ifdef ANPR_WITH_OPENCV
  cv::VideoCapture capture;
#endif
};
FileVideoSource::FileVideoSource(std::string camera_id, std::string path, bool loop)
    : impl_(std::make_unique<Impl>()) { impl_->camera_id=std::move(camera_id); impl_->path=std::move(path); impl_->loop=loop; }
FileVideoSource::~FileVideoSource() { close(); }
bool FileVideoSource::open() {
#ifdef ANPR_WITH_OPENCV
  impl_->opened = impl_->capture.open(impl_->path);
#else
  impl_->opened = false;
#endif
  impl_->frame_id=0;
  return impl_->opened;
}
std::optional<Frame> FileVideoSource::read() {
#ifdef ANPR_WITH_OPENCV
  if (!impl_->opened) return std::nullopt;
  cv::Mat image;
  if (!impl_->capture.read(image) || image.empty()) {
    if (!impl_->loop) return std::nullopt;
    impl_->capture.set(cv::CAP_PROP_POS_FRAMES, 0);
    if (!impl_->capture.read(image) || image.empty()) return std::nullopt;
  }
  Frame frame;
  frame.camera_id=impl_->camera_id; frame.frame_id=++impl_->frame_id;
  frame.received_time_utc=std::chrono::system_clock::now();
  frame.capture_time_utc=frame.received_time_utc;
  frame.width=image.cols; frame.height=image.rows; frame.channels=static_cast<int>(image.channels());
  if (!image.isContinuous()) image=image.clone();
  frame.pixels.assign(image.datastart, image.dataend);
  return frame;
#else
  return std::nullopt;
#endif
}
void FileVideoSource::close() noexcept {
#ifdef ANPR_WITH_OPENCV
  impl_->capture.release();
#endif
  impl_->opened=false;
}
bool FileVideoSource::is_open() const noexcept { return impl_->opened; }

struct RTSPVideoSource::Impl {
  std::string camera_id, uri;
  int max_delay{60};
  bool opened{false};
  std::uint64_t frame_id{0};
  int reconnect_delay{1};
  std::chrono::steady_clock::time_point reconnect_at{};
#ifdef ANPR_WITH_OPENCV
  cv::VideoCapture capture;
#endif
};
RTSPVideoSource::RTSPVideoSource(std::string camera_id, std::string uri, int max_delay)
    : impl_(std::make_unique<Impl>()) { impl_->camera_id=std::move(camera_id); impl_->uri=std::move(uri); impl_->max_delay=std::max(1,max_delay); }
RTSPVideoSource::~RTSPVideoSource() { close(); }
bool RTSPVideoSource::open() {
#ifdef ANPR_WITH_OPENCV
  impl_->opened=impl_->capture.open(impl_->uri, cv::CAP_FFMPEG);
#else
  impl_->opened=false;
#endif
  if(impl_->opened) impl_->reconnect_delay=1;
  else impl_->reconnect_at=std::chrono::steady_clock::now()+std::chrono::seconds(impl_->reconnect_delay);
  return impl_->opened;
}
std::optional<Frame> RTSPVideoSource::read() {
#ifdef ANPR_WITH_OPENCV
  if(!impl_->opened) {
    if(std::chrono::steady_clock::now()<impl_->reconnect_at) return std::nullopt;
    const int delay=impl_->reconnect_delay;
    if(!open()) impl_->reconnect_delay=std::min(impl_->max_delay,std::max(1,delay*2));
    if(!impl_->opened) return std::nullopt;
  }
  cv::Mat image;
  if (!impl_->capture.read(image) || image.empty()) {
    close(); impl_->reconnect_at=std::chrono::steady_clock::now()+std::chrono::seconds(impl_->reconnect_delay);
    impl_->reconnect_delay=std::min(impl_->max_delay,std::max(1,impl_->reconnect_delay*2));
    return std::nullopt;
  }
  Frame frame;
  frame.camera_id=impl_->camera_id; frame.frame_id=++impl_->frame_id;
  frame.received_time_utc=std::chrono::system_clock::now();
  frame.capture_time_utc=frame.received_time_utc;
  frame.capture_time_trusted=false;
  frame.width=image.cols; frame.height=image.rows; frame.channels=static_cast<int>(image.channels());
  if (!image.isContinuous()) image=image.clone();
  frame.pixels.assign(image.datastart, image.dataend);
  return frame;
#else
  return std::nullopt;
#endif
}
void RTSPVideoSource::close() noexcept {
#ifdef ANPR_WITH_OPENCV
  impl_->capture.release();
#endif
  impl_->opened=false;
}
bool RTSPVideoSource::is_open() const noexcept { return impl_->opened; }

FrameScheduler::FrameScheduler(double target_fps) {
  if (target_fps <= 0.0) throw std::invalid_argument("target_fps must be positive");
  interval_=std::chrono::duration<double>(1.0/target_fps);
}
bool FrameScheduler::should_process(UtcTime frame_time) {
  if (!last_admitted_ || frame_time < *last_admitted_ || frame_time - *last_admitted_ >= interval_) {
    last_admitted_=frame_time; return true;
  }
  return false;
}
void FrameScheduler::reset() { last_admitted_.reset(); }

}  // namespace prishtina
