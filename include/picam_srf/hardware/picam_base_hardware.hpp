#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "srf_engine/hardware/hardware.hpp"

namespace picam_srf {

// One camera frame: rgb8, rows `step` bytes apart (step >= width * 3: camera rows end in padding).
struct PicamImage {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::uint32_t step = 0;
  std::vector<std::uint8_t> data;
  double stamp = 0.0;  // when the sensor took it (s, the engine's clock: real = system time, simulator = sim time)
};

struct PicamStats {
  std::string camera;           // what runs, e.g. "imx219 640x480 (sensor 1640x1232)"; empty = nothing yet
  std::string trouble;          // why it is not connected, and what to do about it
  std::uint64_t frames = 0;     // the camera delivered, taken or not
  std::uint64_t dropped = 0;    // missing in the camera's own numbering
  std::int32_t exposure_us = 0; // of the latest frame
  float analogue_gain = 0.0F;   // of the latest frame
};

// Device interface shared by the real PicamHardware (libcamera) and a stand-in (tests, simulator).
// One thread calls everything but is_connected() and stats(), which may come from any thread.
class PicamBaseHardware : public srf_engine::hardware::Hardware {
 public:
  // Waits up to `timeout` s for a frame that was not handed out yet. The newest wins: older ones nobody took are gone.
  [[nodiscard]] virtual std::optional<PicamImage> wait_image(double timeout) = 0;
  [[nodiscard]] virtual PicamStats stats() const = 0;
};

}  // namespace picam_srf
