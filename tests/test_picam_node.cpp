#include <atomic>
#include <chrono>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "fake_picam.hpp"
#include "picam_srf/nodes/picam_node.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/device/device_manager.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/parameter_rpc.hpp"
#include "test_framework.hpp"
#include "test_images.hpp"

namespace msgs = srf_engine::msgs;

namespace {

struct Seen {
  std::mutex mutex;
  std::map<std::string, msgs::Image> images;  // the latest by topic
  std::string health;                         // the latest
  std::vector<std::string> healths;           // every change
  std::map<std::string, std::string> values;
};

// true as soon as all of it was seen together; what comes after that does not matter
template <typename Ready>
bool wait_for(Seen& seen, const Ready& ready) {
  for (int i = 0; i < 4000; ++i) {
    {
      std::lock_guard<std::mutex> lock(seen.mutex);
      if (ready()) return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  return false;
}

struct Watch {
  Watch(srf_engine::Context& context, Seen& seen) {
    auto& topics = context.topics();
    const auto keep = [&seen](const std::string& topic) {
      return [&seen, topic](const msgs::Image& m) {
        std::lock_guard<std::mutex> lock(seen.mutex);
        seen.images[topic] = m;
      };
    };
    compressed = topics.subscribe<msgs::Image>("camera/image_raw/compressed", keep("compressed"));
    raw = topics.subscribe<msgs::Image>("camera/image_raw", keep("raw"));
    health = topics.subscribe<msgs::DiagnosticArray>("diagnostics", [&seen](const msgs::DiagnosticArray& m) {
      std::lock_guard<std::mutex> lock(seen.mutex);
      for (const auto& status : m.status) {
        if (status.name != "Picam") continue;
        if (seen.health != status.message) seen.healths.push_back(status.message);
        seen.health = status.message;
        seen.values.clear();
        for (const auto& entry : status.values) seen.values[entry.key] = entry.value;
      }
    });
  }
  srf_engine::Subscription<msgs::Image> compressed, raw;
  srf_engine::Subscription<msgs::DiagnosticArray> health;
};

// Shows the camera a new picture every 10 ms, taken 20 ms ago
class Scene {
 public:
  Scene(srf_engine::Context& context, FakePicam& camera) : thread_([this, &context, &camera] {
    while (!closing_) {
      if (!dark) camera.show(test_images::red_blue(48, 32, 16, context.now() - age));
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
  }) {}
  ~Scene() {
    closing_ = true;
    thread_.join();
  }
  std::atomic<bool> dark{false};
  std::atomic<double> age{0.02};

 private:
  std::atomic<bool> closing_{false};
  std::thread thread_;
};

void enable(srf_engine::Context& context, const std::string& name, bool on) {
  using namespace msgs::rcl_interfaces;
  SetParametersRequest request;
  request.parameters.push_back({name, srf_engine::parameter_value_message(on)});
  const auto response = context.services().call<SetParametersRequest, SetParametersResponse>("picam/set_parameters", request);
  CHECK(response.results.size() == 1 && response.results[0].successful);
}

}  // namespace

SRF_TEST(picam_node_publishes_jpeg_and_nothing_else_by_default) {
  FakePicam camera;
  srf_engine::Context context;
  Seen seen;
  const Watch watch(context, seen);
  picam_srf::PicamNode node(context, camera, "picam", {{"diagnostics_period", 0.05}});
  (void)context.devices().start();
  const double before = context.now();
  const Scene scene(context, camera);
  CHECK(wait_for(seen, [&] { return seen.images.count("compressed") == 1 && seen.health == "ok" && seen.values.count("image_age") == 1; }));
  std::lock_guard<std::mutex> lock(seen.mutex);
  CHECK_EQ(std::size_t{0}, seen.images.count("raw"));
  const auto& image = seen.images["compressed"];
  CHECK_EQ(std::string("jpeg"), image.encoding);
  CHECK_EQ(std::string("camera_optical_frame"), image.header.frame_id);
  CHECK_EQ(48U, image.width);
  CHECK(image.header.stamp > before - 1.0 && image.header.stamp <= context.now() - 0.02);  // when it was taken, not when it was sent
  CHECK(!image.data.empty() && test_images::is_red_blue(test_images::decode(image.data)));
  CHECK_EQ(std::string("off"), seen.values["raw_rate"]);
  CHECK_EQ(std::string("true"), seen.values["connected"]);
  CHECK_EQ(std::string("3"), seen.values["dropped_frames"]);
  CHECK_EQ(std::string("8.0"), seen.values["exposure_ms"]);
  CHECK_EQ(std::string("2.0"), seen.values["analogue_gain"]);
}

SRF_TEST(picam_node_stamps_with_the_time_of_the_sensor) {
  FakePicam camera;
  srf_engine::Context context;
  Seen seen;
  const Watch watch(context, seen);
  picam_srf::PicamNode node(context, camera, "picam", {{"enable_raw", true}});
  (void)context.devices().start();
  double taken = 0.0;
  CHECK(wait_for(seen, [&] {
    if (taken == 0.0 && camera.is_connected()) taken = context.now() - 0.123, camera.show(test_images::red_blue(48, 32, 16, taken));
    return seen.images.size() == 2;
  }));
  std::lock_guard<std::mutex> lock(seen.mutex);
  CHECK_EQ(taken, seen.images["compressed"].header.stamp);
  CHECK_EQ(taken, seen.images["raw"].header.stamp);
  const auto& raw = seen.images["raw"];
  CHECK_EQ(std::string("rgb8"), raw.encoding);
  CHECK_EQ(48U * 3 + 16, raw.step);
  CHECK(raw.data == test_images::red_blue(48, 32, 16).data);
}

SRF_TEST(picam_node_switches_topics_while_it_runs) {
  FakePicam camera;
  srf_engine::Context context;
  Seen seen;
  const Watch watch(context, seen);
  picam_srf::PicamNode node(context, camera, "picam", {{"diagnostics_period", 0.05}});
  (void)context.devices().start();
  const Scene scene(context, camera);
  const auto quiet = [&seen](const std::string& topic) {  // nothing on it for 100 ms; what was on its way may still come before that
    for (int i = 0; i < 20; ++i) {
      {
        std::lock_guard<std::mutex> lock(seen.mutex);
        seen.images.erase(topic);
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      std::lock_guard<std::mutex> lock(seen.mutex);
      if (seen.images.count(topic) == 0) return true;
    }
    return false;
  };
  CHECK(wait_for(seen, [&] { return seen.images.count("compressed") == 1 && seen.health == "ok"; }));
  enable(context, "enable_compressed", false);
  CHECK(quiet("compressed"));
  CHECK(wait_for(seen, [&] { return seen.health == "connected, everything is off" && seen.values["compressed_rate"] == "off" && seen.values["camera_fps"] != "0.0"; }));
  const auto taken = camera.taken();
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  CHECK_EQ(taken, camera.taken());  // no work for a picture nobody gets
  enable(context, "enable_raw", true);
  CHECK(wait_for(seen, [&] { return seen.images.count("raw") == 1 && seen.health == "ok"; }));
  CHECK(quiet("compressed"));
  enable(context, "enable_raw", false);
  CHECK(quiet("raw"));
  enable(context, "enable_compressed", true);
  CHECK(wait_for(seen, [&] { return seen.images.count("compressed") == 1; }));
  CHECK_EQ(1, camera.connects());
}

SRF_TEST(picam_node_drops_late_images) {
  FakePicam camera;
  srf_engine::Context context;
  Seen seen;
  const Watch watch(context, seen);
  picam_srf::PicamNode node(context, camera, "picam", {{"diagnostics_period", 0.05}});
  (void)context.devices().start();
  Scene scene(context, camera);
  scene.age = 0.8;
  CHECK(wait_for(seen, [&] { return seen.health.find("older than 0.5 s") != std::string::npos && seen.values["late_frames"] != "0"; }));
  scene.age = 0.0;
  CHECK(wait_for(seen, [&] { return seen.images.count("compressed") == 1 && seen.health == "ok"; }));
  std::lock_guard<std::mutex> lock(seen.mutex);
  CHECK(context.now() - seen.images["compressed"].header.stamp < 0.5);
}

SRF_TEST(picam_node_says_what_is_wrong_and_tries_again) {
  FakePicam camera;
  camera.set_trouble("no camera found - check the ribbon cable");
  srf_engine::Context context;
  Seen seen;
  const Watch watch(context, seen);
  picam_srf::PicamNode node(context, camera, "picam", {{"diagnostics_period", 0.05}});
  (void)context.devices().start();
  const Scene scene(context, camera);
  CHECK(wait_for(seen, [&] { return seen.health == "no camera found - check the ribbon cable" && seen.values["connected"] == "false"; }));
  camera.set_trouble("");
  CHECK(wait_for(seen, [&] { return seen.images.count("compressed") == 1 && seen.health == "ok"; }));
}

SRF_TEST(picam_node_opens_a_silent_camera_again) {
  FakePicam camera;
  srf_engine::Context context;
  Seen seen;
  const Watch watch(context, seen);
  picam_srf::PicamNode node(context, camera, "picam", {{"diagnostics_period", 0.05}, {"data_timeout", 0.3}});
  (void)context.devices().start();
  Scene scene(context, camera);
  CHECK(wait_for(seen, [&] { return seen.health == "ok"; }));
  scene.dark = true;
  CHECK(wait_for(seen, [&] { return seen.health.find("no images") != std::string::npos; }));
  for (int i = 0; i < 1600 && camera.connects() < 3; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
  CHECK(camera.connects() >= 3);
  {
    std::lock_guard<std::mutex> lock(seen.mutex);
    CHECK(seen.health.find("no images") != std::string::npos);
    CHECK_EQ(seen.healths.back(), seen.health);
    CHECK(seen.healths.size() <= 3);  // opening, ok, no images: opening it again does not look like a recovery
    seen.images.clear();
  }
  scene.dark = false;
  CHECK(wait_for(seen, [&] { return seen.images.count("compressed") == 1 && seen.health == "ok"; }));
}

SRF_TEST(picam_node_camera_name_prefixes_topics_and_frame) {  // two cameras on one robot (Raspberry Pi 5)
  FakePicam front_camera, rear_camera;
  srf_engine::Context context;
  const picam_srf::PicamNode front(context, front_camera, "picam_front", {{"camera_name", std::string("front")}});
  const picam_srf::PicamNode rear(context, rear_camera, "picam_rear", {{"camera_name", std::string("rear")}, {"compressed_topic", std::string("camera/color/image_raw")}});
  (void)context.devices().start();
  CHECK_EQ(std::string("front/image_raw/compressed"), front.get_parameter_as<std::string>("compressed_topic"));
  CHECK_EQ(std::string("front/image_raw"), front.get_parameter_as<std::string>("raw_topic"));
  CHECK_EQ(std::string("front_optical_frame"), front.get_parameter_as<std::string>("frame_id"));
  CHECK_EQ(std::string("camera/color/image_raw"), rear.get_parameter_as<std::string>("compressed_topic"));  // given explicitly: wins
  CHECK_EQ(std::string("rear_optical_frame"), rear.get_parameter_as<std::string>("frame_id"));
}

SRF_TEST(picam_node_ends_quickly) {  // also while it waits for the next try
  FakePicam camera;
  camera.set_trouble("no camera found");
  srf_engine::Context context;
  double asked = 0.0;
  {
    const picam_srf::PicamNode node(context, camera);
    for (int i = 0; i < 1000 && camera.connects() == 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    asked = context.now();
  }
  CHECK(context.now() - asked < 1.0);
  CHECK(!camera.is_connected());
}
