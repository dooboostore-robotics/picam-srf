#include "picam_srf/capture_math.hpp"

namespace picam_srf {

std::optional<SensorSize> full_view_mode(const std::vector<SensorSize>& modes, SensorSize sensor) {
  constexpr double kHalf = 0.45;
  std::optional<SensorSize> best;
  for (const auto& mode : modes) {
    if (mode.width < kHalf * sensor.width || mode.height < kHalf * sensor.height) continue;
    if (!best || static_cast<std::uint64_t>(mode.width) * mode.height < static_cast<std::uint64_t>(best->width) * best->height) best = mode;
  }
  return best;
}

double to_system_time(std::int64_t sensor_ns, std::int64_t steady_now_ns, double system_now) {
  return system_now - static_cast<double>(steady_now_ns - sensor_ns) * 1e-9;
}

}  // namespace picam_srf
