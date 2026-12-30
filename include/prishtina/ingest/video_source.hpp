#pragma once

#include "prishtina/core/types.hpp"

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

namespace prishtina {

class FrameQueue {
 public:
  explicit FrameQueue(std::size_t capacity);
  bool push(Frame frame);
  std::optional<Frame> pop();
  void close();
  std::size_t size() const;
  std::uint64_t dropped_frames() const;
 private:
  const std::size_t capacity_;
  mutable std::mutex mutex_;
  std::condition_variable available_;
  std::deque<Frame> frames_;
  bool closed_{false};
  std::uint64_t dropped_{0};
};

class VideoSource {
 public:
  virtual ~VideoSource() = default;
  virtual bool open() = 0;
  virtual std::optional<Frame> read() = 0;
  virtual void close() noexcept = 0;
  virtual bool is_open() const noexcept = 0;
};

class FileVideoSource final : public VideoSource {
 public:
  FileVideoSource(std::string camera_id, std::string path, bool loop);
  ~FileVideoSource() override;
  bool open() override;
  std::optional<Frame> read() override;
  void close() noexcept override;
  bool is_open() const noexcept override;
 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

class RTSPVideoSource final : public VideoSource {
 public:
  RTSPVideoSource(std::string camera_id, std::string uri, int max_reconnect_delay_seconds);
  ~RTSPVideoSource() override;
  bool open() override;
  std::optional<Frame> read() override;
  void close() noexcept override;
  bool is_open() const noexcept override;
 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

class FrameScheduler {
 public:
  explicit FrameScheduler(double target_fps);
  bool should_process(UtcTime frame_time);
  void reset();
 private:
  std::chrono::duration<double> interval_;
  std::optional<UtcTime> last_admitted_;
};

}  // namespace prishtina
