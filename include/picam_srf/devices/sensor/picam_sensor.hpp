#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>

#include "picam_srf/hardware/picam_base_hardware.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/device/sensor.hpp"

namespace picam_srf {

enum Kind : std::size_t { kCompressed, kRaw };
constexpr std::size_t kKinds = 2;

// Sensor logic layer for the camera: takes its newest image, encodes and publishes it. Never waits: the sensor loop is shared with the lidar and the IMU.
// Opening a camera takes long, so PicamNode does that on a thread of its own, with open() and close() of this class: nothing is read meanwhile.
class PicamSensor final : public srf_engine::device::Sensor {
 public:
  struct Options {
    std::array<std::string, kKinds> topics;
    std::array<srf_engine::Parameter<bool>, kKinds> enabled;  // what is off is not encoded either
    srf_engine::Parameter<std::int64_t> jpeg_quality;
    std::string frame_id;
    std::string node;  // the node it publishes for: nothing is taken while that node is not active
  };
  struct Counts {
    std::array<std::uint64_t, kKinds> messages{};
    std::uint64_t late = 0;
    double image_stamp = -1.0;  // of the last image published, < 0 = none yet
  };

  PicamSensor(srf_engine::Context& context, PicamBaseHardware& camera, Options options);

  [[nodiscard]] bool is_connected() const override { return camera_.is_connected(); }
  bool read(double time, double period) override;
  [[nodiscard]] Counts counts() const;

  void open();
  void close();

 private:
  void publish(PicamImage image);

  PicamBaseHardware& camera_;
  std::mutex camera_mutex_;  // one thread at a time: open, close, take an image
  const Options options_;
  mutable std::mutex mutex_;
  Counts counts_;  // (mutex_)
};

}  // namespace picam_srf
