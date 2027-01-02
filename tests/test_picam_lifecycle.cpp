// The state of PicamNode follows the camera; a person's choice comes first
#include <atomic>
#include <chrono>
#include <string>
#include <thread>

#include "fake_picam.hpp"
#include "picam_srf/nodes/picam_node.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/device/device_manager.hpp"
#include "srf_engine/msgs.hpp"
#include "test_framework.hpp"
#include "test_images.hpp"

using namespace std::chrono_literals;

namespace {
template <typename Ready>
bool eventually(const Ready& ready, std::chrono::milliseconds limit = 8000ms) {
  const auto end = std::chrono::steady_clock::now() + limit;
  while (!ready() && std::chrono::steady_clock::now() < end) std::this_thread::sleep_for(5ms);
  return ready();
}
template <typename Node>
bool state(const Node& node, const std::string& label) {
  return eventually([&] { return node.get_current_state().label == label; });
}
}  // namespace

SRF_TEST(picam_node_is_active_while_images_come) {
  FakePicam camera;
  camera.set_trouble("no camera found");
  srf_engine::Context context;
  std::atomic<int> images{0};
  std::atomic<bool> dark{false}, closing{false};
  const auto subscription = context.topics().subscribe<srf_engine::msgs::Image>("camera/image_raw/compressed", [&](const srf_engine::msgs::Image&) { ++images; });
  std::thread scene([&] {
    for (; !closing; std::this_thread::sleep_for(10ms))
      if (!dark) camera.show(test_images::red_blue(48, 32, 16, context.now()));
  });
  const auto more = [&] {
    const int before = images;
    return eventually([&] { return images > before + 2; });
  };
  {
    picam_srf::PicamNode node(context, camera);
    (void)context.devices().start();
    CHECK_EQ(std::string("inactive"), node.get_current_state().label);
    CHECK(eventually([&] { return camera.connects() > 0; }));
    camera.set_trouble("");
    CHECK(state(node, "active"));
    CHECK(more());
    camera.set_trouble("the camera was disconnected");
    camera.disconnect();
    CHECK(state(node, "inactive"));
    CHECK_EQ(std::string("the camera was disconnected"), node.state_reason());
    camera.set_trouble("");
    CHECK(state(node, "active"));
    CHECK(more());

    dark = true;  // connected, but nothing comes: opened again and again, never active in between
    CHECK(state(node, "inactive"));
    const int opened = camera.connects();
    CHECK(eventually([&] {
      CHECK_EQ(std::string("inactive"), node.get_current_state().label);
      return camera.connects() >= opened + 2;
    }, 12000ms));
    dark = false;
    CHECK(state(node, "active"));

    CHECK(node.deactivate("not needed"));
    std::this_thread::sleep_for(200ms);
    const int before = images;
    const auto taken = camera.taken();
    std::this_thread::sleep_for(400ms);
    CHECK_EQ(before, images.load());
    CHECK(camera.taken() == taken);  // nothing is copied or encoded for nobody
    CHECK(camera.is_connected());
    CHECK_EQ(std::string("not needed"), node.state_reason());
    CHECK(node.activate());
    CHECK(more());

    CHECK(node.deactivate() && node.cleanup());
    CHECK(!camera.is_connected());
    CHECK(node.configure());
    (void)node.activate();  // active with the first image
    CHECK(state(node, "active"));
    CHECK(more());
  }
  CHECK(!camera.is_connected());
  closing = true;
  scene.join();
}
