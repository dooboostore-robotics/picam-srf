#pragma once

#include <memory>
#include <optional>
#include <string>

#include "picam_srf/hardware/picam_base_hardware.hpp"

namespace picam_srf {

// Raspberry Pi camera module on the CSI port, through libcamera. The camera's own image processor scales and converts to
// RGB; this class only copies the frame that is asked for. Several cameras (Raspberry Pi 5: two) = one PicamHardware each.
class PicamHardware final : public PicamBaseHardware {
 public:
  struct Options {  // names as in ROS camera_ros and libcamera
    std::string camera = "0";  // number in libcamera's list, or its id ("/base/soc/i2c0mux/i2c@1/imx219@10")
    int width = 640;
    int height = 480;
    double fps = 15.0;            // also the limit of the automatic exposure: never longer than one frame
    int exposure_time = 0;        // µs; 0 = automatic exposure and gain
    double analogue_gain = 1.0;   // with exposure_time only
  };

  PicamHardware();
  explicit PicamHardware(Options options);
  ~PicamHardware() override;

  PicamHardware(const PicamHardware&) = delete;
  PicamHardware& operator=(const PicamHardware&) = delete;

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
