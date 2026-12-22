#pragma once

#include <memory>
#include <optional>
#include <string>

#include "picam_srf/picam_camera.hpp"

namespace picam_srf {

// Raspberry Pi camera module on the CSI port, through libcamera. The camera's own image processor scales and converts to
// RGB; this class only copies the frame that is asked for. Several cameras (Raspberry Pi 5: two) = one PicamDevice each.
class PicamDevice final : public PicamCamera {
 public:
  struct Options {  // names as in ROS camera_ros and libcamera
    std::string camera = "0";  // number in libcamera's list, or its id ("/base/soc/i2c0mux/i2c@1/imx219@10")
    int width = 640;
    int height = 480;
    double fps = 15.0;            // also the limit of the automatic exposure: never longer than one frame
    int exposure_time = 0;        // µs; 0 = automatic exposure and gain
    double analogue_gain = 1.0;   // with exposure_time only
  };

  PicamDevice();
  explicit PicamDevice(Options options);
  ~PicamDevice() override;

  PicamDevice(const PicamDevice&) = delete;
  PicamDevice& operator=(const PicamDevice&) = delete;

  void start() override { connect(); }
  void stop() override { disconnect(); }
  void connect() override;
  void disconnect() override;
  [[nodiscard]] bool is_connected() const override;

  [[nodiscard]] std::optional<PicamImage> wait_image(double timeout) override;
  [[nodiscard]] PicamStats stats() const override;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace picam_srf
