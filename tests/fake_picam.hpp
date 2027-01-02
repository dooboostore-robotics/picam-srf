#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

#include "picam_srf/hardware/picam_base_hardware.hpp"

// A stand-in for the camera: hands out the frames the test shows it. Like the real one it keeps only the newest.
class FakePicam final : public picam_srf::PicamBaseHardware {
 public:
  void start() override { connect(); }
  void stop() override { disconnect(); }
  void connect() override {
    std::lock_guard<std::mutex> lock(mutex_);
    ++connects_;
    connected_ = stats_.trouble.empty();
  }
  void disconnect() override {
    std::lock_guard<std::mutex> lock(mutex_);
    connected_ = false;
    image_.reset();
  }
  [[nodiscard]] bool is_connected() const override {
    std::lock_guard<std::mutex> lock(mutex_);
    return connected_;
  }
  [[nodiscard]] std::optional<picam_srf::PicamImage> wait_image(double timeout) override {
    std::unique_lock<std::mutex> lock(mutex_);
    arrived_.wait_for(lock, std::chrono::duration<double>(timeout), [this] { return image_.has_value(); });
    if (image_) ++taken_;
    return std::exchange(image_, std::nullopt);
  }
  [[nodiscard]] picam_srf::PicamStats stats() const override {
    std::lock_guard<std::mutex> lock(mutex_);
    return stats_;
  }

  // The test's side
  void show(picam_srf::PicamImage image) {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (!connected_) return;
      image_ = std::move(image);
      ++stats_.frames;
      stats_.camera = "imx219 6x4 (sensor 1640x1232)";
      stats_.exposure_us = 8000;
      stats_.analogue_gain = 2.0F;
      stats_.dropped = 3;
    }
    arrived_.notify_one();
  }
  void set_trouble(std::string trouble) {  // "" = the next connect() works
    std::lock_guard<std::mutex> lock(mutex_);
    stats_.trouble = std::move(trouble);
  }
  [[nodiscard]] int connects() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return connects_;
  }
  [[nodiscard]] std::uint64_t taken() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return taken_;
  }

 private:
  mutable std::mutex mutex_;
  std::condition_variable arrived_;
  bool connected_ = false;
  int connects_ = 0;
  std::uint64_t taken_ = 0;
  std::optional<picam_srf::PicamImage> image_;
  picam_srf::PicamStats stats_;
};
