#pragma once

#include <cstdint>
#include <optional>
#include <vector>

// The calculations of PicamHardware that need no libcamera.
namespace picam_srf {

struct SensorSize {
  unsigned width = 0;
  unsigned height = 0;
  bool operator==(const SensorSize&) const = default;
};

// The smallest sensor mode that sees the whole picture. Left alone, libcamera takes the mode nearest to the image size, and
// on several modules that one is cut out of the middle (Camera Module 2 at 640x480: about 2.5x zoom). Every module has a
// whole-picture mode that joins 2x2 pixels, so a mode counts from half the sensor's size up (0.45: drivers round).
// nullopt = no such mode.
[[nodiscard]] std::optional<SensorSize> full_view_mode(const std::vector<SensorSize>& modes, SensorSize sensor);

// libcamera stamps a frame with the time since boot (ns). The same moment in system time (s), from both clocks read together
[[nodiscard]] double to_system_time(std::int64_t sensor_ns, std::int64_t steady_now_ns, double system_now);

}  // namespace picam_srf
