#include "picam_srf/simulator/hardware/simulated_picam_hardware.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <numbers>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "picam_srf/nodes/picam_node.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/device/device_manager.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/parameter_rpc.hpp"
#include "srf_engine/time/simulated_time_source.hpp"
#include "srf_simulator/config/world_config.hpp"
#include "srf_simulator/world.hpp"
#include "test_framework.hpp"

namespace msgs = srf_engine::msgs;
namespace srender = srf_simulator::render;
using picam_srf::simulator::Module;
using picam_srf::simulator::SimulatedPicamHardware;
using picam_srf::simulator::SimulatedPicamOptions;

namespace {

// A camera 0.2 m above the floor that looks along the robot's x
const std::string kUrdf = R"(<robot name="r"><link name="base_footprint"/><link name="camera_optical_frame"/>
<joint name="j" type="fixed"><parent link="base_footprint"/><child link="camera_optical_frame"/>
<origin xyz="0 0 0.2" rpy="-1.5707963267948966 0 -1.5707963267948966"/></joint></robot>)";

struct Mount final : srf_simulator::mounts::CameraMount {
  std::function<void(double)> callback;
  msgs::Pose2D pose;
  void set_camera_callback(const void*, std::function<void(double)> f) override { callback = std::move(f); }
  msgs::Pose2D base_pose() const override { return pose; }
  std::map<std::string, double> joint_positions() const override { return {}; }
};

// A glowing red board, 0.6 m wide and 0.4 m high, 2 m in front of the lens
struct Board final : srender::SceneSource {
  void add_render_instances(std::vector<srender::Instance>& out, bool) const override {
    srender::Instance board;
    board.mesh = srender::make_box(0.001, 0.6, 0.4);
    board.pose = srender::Pose::translation(2.0005, 0.0, 0.2);
    board.material.color = {1.0F, 0.0F, 0.0F};
    board.material.emissive = 1.0F;
    out.push_back(board);
  }
};

SimulatedPicamOptions options_of(const Module& module, int width, int height) {
  SimulatedPicamOptions options;
  options.module = module;
  options.width = width, options.height = height;
  options.urdf_text = kUrdf;
  options.noisy = false;
  return options;
}

std::optional<picam_srf::PicamImage> shoot(const SimulatedPicamOptions& options, double stamp = 1.0) {
  Mount mount;
  const Board scene;
  SimulatedPicamHardware camera(options);
  camera.attach(mount, &scene);
  camera.connect();
  mount.callback(stamp);
  return camera.wait_image(10.0);
}

// Pixels of the board along the middle row and the middle column
std::array<int, 2> board_pixels(const picam_srf::PicamImage& image) {
  const auto red = [&image](std::uint32_t x, std::uint32_t y) {
    const auto* p = image.data.data() + y * image.step + x * 3;
    return p[0] > 100 && p[1] < 60;
  };
  std::array<int, 2> count{};
  for (std::uint32_t x = 0; x < image.width; ++x) count[0] += red(x, image.height / 2);
  for (std::uint32_t y = 0; y < image.height; ++y) count[1] += red(image.width / 2, y);
  return count;
}

}  // namespace

SRF_TEST(simulated_picam_draws_a_known_board_as_large_as_each_module_sees_it) {
  // At 2 m, 0.6 x 0.4 m; the whole sensor sees 2 · 2 m · tan(fov / 2). 4:3 and 16:9 images on sensors of the same shape
  const auto check = [](const Module& module, int width, int height) {
    const auto image = shoot(options_of(module, width, height));
    CHECK(image.has_value());
    if (!image) return;
    const auto pixels = board_pixels(*image);
    const double seen = 4.0 * std::tan(module.hfov_deg * std::numbers::pi / 360.0);
    CHECK_NEAR(0.6 / seen * width, pixels[0], 3.0);
    CHECK_NEAR(0.4 / seen * width, pixels[1], 3.0);  // square pixels
  };
  check(Module::v1(), 640, 480);
  check(Module::v2(), 640, 480);
  check(Module::v3(), 768, 432);
  check(Module::v3_wide(), 768, 432);
  check(Module::hq(6.0), 640, 480);
  CHECK_NEAR(55.3, Module::hq(6.0).hfov_deg, 0.1);  // 2 · atan(6.287 / 12)
}

SRF_TEST(simulated_picam_cuts_off_what_does_not_fit_the_image_shape) {
  srender::Camera camera;
  camera.width = 640, camera.height = 480;  // Module 3 is 16:9: the height stays whole, the sides go
  picam_srf::simulator::set_lens(camera, Module::v3());
  CHECK_NEAR(41.0, 2.0 * std::atan(240.0 / camera.fy) * 180.0 / std::numbers::pi, 1.0);  // published: 41
  CHECK_NEAR(51.9, 2.0 * std::atan(320.0 / camera.fx) * 180.0 / std::numbers::pi, 0.1);
  camera.width = 1280, camera.height = 480;  // wider than the sensor: the width stays whole
  picam_srf::simulator::set_lens(camera, Module::v2());
  CHECK_NEAR(62.2, 2.0 * std::atan(640.0 / camera.fx) * 180.0 / std::numbers::pi, 0.01);
}

SRF_TEST(simulated_picam_runs_the_real_node_on_simulated_time) {
  auto clock = std::make_shared<srf_engine::SimulatedTimeSource>();
  srf_engine::Context::Options context_options;
  context_options.time_source = clock;
  srf_engine::Context context(context_options);
  std::mutex mutex;
  std::vector<double> stamps;
  std::string health;
  const auto images = context.topics().subscribe<msgs::Image>("camera/image_raw/compressed", [&](const msgs::Image& m) {
    std::lock_guard<std::mutex> lock(mutex);
    stamps.push_back(m.header.stamp);
  });
  const auto diagnostics = context.topics().subscribe<msgs::DiagnosticArray>("diagnostics", [&](const msgs::DiagnosticArray& m) {
    std::lock_guard<std::mutex> lock(mutex);
    for (const auto& status : m.status)
      if (status.name == "Picam") health = status.message;
  });

  srf_simulator::World world(srf_simulator::WorldConfig::load("package://srf_simulator/worlds/maze.yaml", srf_simulator::with_simulator_package({})));
  Mount mount;
  SimulatedPicamHardware camera(options_of(Module::v2(), 160, 120));
  camera.attach(mount, nullptr, &world);
  picam_srf::PicamNode node(context, camera);
  (void)context.devices().start();
  // 30 frames a simulated second, about as fast as real time
  const auto run_until = [&](const std::function<bool()>& ready) {
    for (int i = 0; i < 600; ++i) {
      world.step(1.0 / 30.0);
      clock->set(world.time());
      mount.callback(world.time());
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
      std::lock_guard<std::mutex> lock(mutex);
      if (ready()) return true;
    }
    return false;
  };
  CHECK(run_until([&] { return stamps.size() >= 10 && health == "ok"; }));
  {
    std::lock_guard<std::mutex> lock(mutex);
    for (const double stamp : stamps) {
      CHECK(stamp > 0.0 && stamp <= world.time());  // simulated seconds, not today's date
      CHECK_NEAR(0.0, std::remainder(stamp, 1.0 / 30.0), 1e-6);  // of the tick, not of the end of the drawing
    }
    CHECK(std::is_sorted(stamps.begin(), stamps.end()));
  }

  const auto enable = [&context](bool on) {
    using namespace msgs::rcl_interfaces;
    SetParametersRequest request;
    request.parameters.push_back({"enable_compressed", srf_engine::parameter_value_message(on)});
    const auto response = context.services().call<SetParametersRequest, SetParametersResponse>("picam/set_parameters", request);
    CHECK(response.results.size() == 1 && response.results[0].successful);
  };
  enable(false);
  CHECK(run_until([&] { return health == "connected, everything is off"; }));
  std::size_t before = 0;
  int ticks = 0;
  CHECK(run_until([&] {  // 20 ticks without a picture
    if (ticks == 0) before = stamps.size();
    return ++ticks > 20;
  }));
  CHECK_EQ(before, stamps.size());
  enable(true);
  CHECK(run_until([&] { return stamps.size() > before + 3 && health == "ok"; }));
  camera.detach();
}
