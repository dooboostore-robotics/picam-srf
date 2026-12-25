// Picam 화면 시험: 진짜 diagnostics 토픽 → 화면 글, 다른 이름 항목은 무시, 켜고 끄기
#include <chrono>
#include <thread>

#include "core/picam_report.hpp"
#include "tui/picam_plugin.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/testing/tui_driver.hpp"
#include "test_framework.hpp"

using namespace std::chrono_literals;
namespace msgs = srf_engine::msgs;

SRF_TEST(picam_screen_shows_camera_values) {
  srf_engine::Context context;
  srf_engine::Node robot(context, "robot", {{"node_diagnostics_period", 0.0}});
  srf_viz::tui::App app(context, {.title = "t"});
  app.install(std::make_unique<picam_srf::viz::PicamTuiPlugin>());
  srf_viz::tui::TuiDriver drive(app, 120, 30);

  drive.press("e");  // 탭 글자 = 바로 그 탭
  CHECK(drive.shows("Main › Picam"));
  CHECK(drive.shows("Picam: no data"));

  msgs::DiagnosticArray array;
  msgs::DiagnosticStatus other;  // 다른 장치 — 보이면 안 된다
  other.name = "Other";
  other.message = "SHOULD_NOT_SHOW";
  msgs::DiagnosticStatus status;
  status.name = "Picam";
  status.level = 1;
  status.message = "check the ribbon cable";
  status.values = {{"connected", "true"}, {"camera", "imx219 640x480"}, {"camera_fps", "15.0"}, {"compressed_rate", "14.9"}, {"raw_rate", "off"}, {"dropped_frames", "2"},
                   {"late_frames", "1"}, {"exposure_ms", "8.3"}, {"analogue_gain", "2.0"}, {"image_age", "0.040"}};
  array.status = {other, status};
  for (int i = 0; i < 100 && !drive.shows("check the ribbon cable"); ++i) {
    robot.publish(srf_engine::DIAGNOSTICS_TOPIC_NAME, array);
    std::this_thread::sleep_for(10ms);
    drive.draw();
  }
  CHECK(drive.shows("Picam  check the ribbon cable"));
  CHECK(drive.shows("camera     ·") && drive.shows("15.0 fps  imx219 640x480"));  // 물결 · 값 · 어느 카메라
  CHECK(drive.shows("sent       JPEG 14.9 fps"));
  CHECK(drive.shows("dropped    2 · late 1"));
  CHECK(drive.shows("exposure   8.3 ms · gain 2.0"));
  CHECK(drive.shows("image age  0.040 s · connected true"));
  CHECK(drive.shows("SHOULD_NOT_SHOW") == false);
}

SRF_TEST(picam_screen_switches_a_topic_through_the_node_parameter) {
  srf_engine::Context context;
  srf_engine::Node camera(context, "picam", {{"node_diagnostics_period", 0.0}});
  const auto raw = camera.declare_parameter<bool>("enable_raw", false);
  srf_viz::tui::App app(context, {.title = "t"});
  app.install(std::make_unique<picam_srf::viz::PicamTuiPlugin>());
  srf_viz::tui::TuiDriver drive(app, 120, 30);
  drive.press("e");
  CHECK(drive.shows("raw: ○ off"));

  msgs::DiagnosticArray array;
  array.status.resize(1);
  array.status[0].name = "Picam";
  const auto press_until = [&](const char* rate, const char* shown, bool expected) {
    array.status[0].values = {{"raw_rate", rate}};
    for (int i = 0; i < 100 && !drive.shows(shown); ++i) {
      camera.publish(srf_engine::DIAGNOSTICS_TOPIC_NAME, array);
      std::this_thread::sleep_for(10ms);
      drive.draw();
    }
    CHECK(drive.shows(shown));
    drive.press("2").press("enter");
    for (int i = 0; i < 100 && raw.value() != expected; ++i) std::this_thread::sleep_for(10ms);
    CHECK(raw.value() == expected);
    for (int i = 0; i < 20; ++i) std::this_thread::sleep_for(5ms), drive.draw();  // 처리 중 창이 닫힌다
  };
  press_until("off", "raw: ○ off", true);
  press_until("15.0", "raw: ● on", false);
}

SRF_TEST(picam_tab_says_why_there_is_nothing_to_see) {
  using picam_srf::viz::trouble;
  const auto has = [](const std::string& text, const char* what) { return text.find(what) != std::string::npos; };
  CHECK(has(trouble(std::nullopt, "Picam", "picam"), "picam runs on the chosen robot"));
  msgs::DiagnosticStatus status;
  status.level = 2;
  status.message = "plug it in";
  status.values = {{"connected", "false"}};
  CHECK(has(trouble(status, "Picam", "picam"), "is not connected: plug it in"));
  status.values = {{"connected", "true"}, {"compressed_rate", "off"}, {"raw_rate", "off"}};
  CHECK(has(trouble(status, "Picam", "picam"), "with the jpeg button"));
  status.level = 0;
  status.values[2].value = "15.0";
  CHECK(trouble(status, "Picam", "picam").empty());
}
