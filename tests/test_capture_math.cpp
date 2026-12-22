#include "picam_srf/capture_math.hpp"

#include "test_framework.hpp"

using picam_srf::full_view_mode;
using picam_srf::SensorSize;

// The modes of the Linux drivers
SRF_TEST(capture_math_picks_the_whole_picture_of_every_module) {
  const auto pick = [](std::vector<SensorSize> modes, SensorSize sensor) { return full_view_mode(modes, sensor).value_or(SensorSize{}); };
  // Module 1 (ov5647): 1920x1080 is cut out
  CHECK((pick({{2592, 1944}, {1920, 1080}, {1296, 972}, {640, 480}}, {2592, 1944}) == SensorSize{1296, 972}));
  // Module 2 (imx219): 1920x1080 and 640x480 are cut out
  CHECK((pick({{3280, 2464}, {1920, 1080}, {1640, 1232}, {640, 480}}, {3280, 2464}) == SensorSize{1640, 1232}));
  // Module 3 (imx708): 1536x864 is cut out
  CHECK((pick({{1536, 864}, {2304, 1296}, {4608, 2592}}, {4608, 2592}) == SensorSize{2304, 1296}));
  // HQ (imx477): 2028x1080 loses the top and the bottom, 1332x990 all sides
  CHECK((pick({{1332, 990}, {2028, 1080}, {2028, 1520}, {4056, 3040}}, {4056, 3040}) == SensorSize{2028, 1520}));
  // Global shutter (imx296): one mode
  CHECK((pick({{1456, 1088}}, {1456, 1088}) == SensorSize{1456, 1088}));
}

SRF_TEST(capture_math_leaves_the_mode_open_when_every_one_is_cut_out) {
  CHECK(!full_view_mode({{640, 480}}, {3280, 2464}));
  CHECK(!full_view_mode({}, {3280, 2464}));
}

SRF_TEST(capture_math_moves_the_sensor_time_to_system_time) {
  // Taken 100 s after boot, seen 40 ms later, when the system clock said 1.8e9
  CHECK_NEAR(1.8e9 - 0.040, picam_srf::to_system_time(100'000'000'000, 100'040'000'000, 1.8e9), 1e-6);
}
