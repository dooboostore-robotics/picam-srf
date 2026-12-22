#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <string>

#include "srf_engine/msgs.hpp"
#include "srf_engine/topic.hpp"
#include "srf_viz/qt/viz_plugin.hpp"

class QDockWidget;
class QLabel;
class QPushButton;
class QTimer;

namespace picam_srf::viz {

// Raspberry Pi camera dock for the Qt viewer: the camera's diagnostics status (PicamNode) — level, message, camera and fps,
// images per second of each topic, dropped images, exposure, image age — and its picture (image_topic, jpeg), which is
// received only while the dock is to be seen.
// One on/off button per topic sets the node's enable_* parameter. Works from a remote viewer. status_name is the node's
// diagnostics_name ("Picam"), node its name.
class PicamQtPlugin final : public srf_viz::qt::VizPlugin {
 public:
  explicit PicamQtPlugin(std::string status_name = "Picam", std::string node = "picam", std::string image_topic = "camera/image_raw/compressed");
  void initialize(srf_viz::qt::VizHost& host) override;
  void shutdown() override;

 private:
  struct State;
  void refresh();
  void show_picture();
  void toggle(std::size_t stream);

  std::string status_name_;
  std::string node_;
  std::string image_topic_;
  srf_viz::qt::VizHost* host_ = nullptr;
  std::shared_ptr<State> state_;
  srf_engine::Subscription<srf_engine::msgs::Image> image_;  // while the dock is to be seen
  bool receiving_ = false;
  QDockWidget* dock_ = nullptr;
  QTimer* timer_ = nullptr;
  QLabel* status_ = nullptr;
  QLabel* camera_ = nullptr;
  std::array<QLabel*, 2> rates_{};         // jpeg, raw
  std::array<QPushButton*, 2> buttons_{};  // the same
  QLabel* dropped_ = nullptr;
  QLabel* exposure_ = nullptr;
  QLabel* age_ = nullptr;
  QLabel* picture_ = nullptr;
};

// Adds the plugin as "picam" (select it with --plugins …,picam).
void register_qt_plugin(srf_viz::qt::VizPluginRegistry& registry, std::string status_name = "Picam", std::string node = "picam",
                        std::string image_topic = "camera/image_raw/compressed");

}  // namespace picam_srf::viz
