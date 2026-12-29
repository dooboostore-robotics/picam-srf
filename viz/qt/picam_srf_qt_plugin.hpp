#pragma once

#include <QString>

#include <array>
#include <cstddef>
#include <memory>
#include <string>

#include "srf_engine/msgs.hpp"
#include "srf_engine/topic/subscription.hpp"
#include "srf_viz/qt/viz_plugin.hpp"

class QDockWidget;
class QLabel;
class QPushButton;
class QTimer;
class QWidget;

namespace srf_viz::qt {
class TimeChartView;
class TopicPicker;
}  // namespace srf_viz::qt

namespace picam_srf::viz {

// Raspberry Pi camera for the Qt viewer (PicamNode).
//   Main tab "Picam": the live picture (image_topic, jpeg; the raw topic — image_topic without /compressed — when only that is on;
//     received only while the tab is to be seen) and graphs of images per second, image age, size of an image and exposure.
//   Right dock "Picam": the diagnostics status — level, message, camera and fps, images per second of each topic, dropped images,
//     exposure, image age — then the topic to read, jpeg_quality and one on/off button per topic (the node's enable_* parameters).
// Works from a remote viewer. status_name is the node's diagnostics_name ("Picam"), node its name.
class PicamQtPlugin final : public srf_viz::qt::VizPlugin {
 public:
  explicit PicamQtPlugin(std::string status_name = "Picam", std::string node = "picam", std::string image_topic = "camera/image_raw/compressed");
  void initialize(srf_viz::qt::VizHost& host) override;
  void shutdown() override;

 private:
  struct State;
  void add_dock();
  void add_tab();
  void refresh();      // the dock
  void refresh_tab();  // the tab, more often
  void receive(const std::string& topic);  // "" = none
  void toggle(std::size_t stream);
  void ask_quality();
  void set_quality(int value);
  bool asking_quality_ = false;

  std::string status_name_;
  std::string node_;
  std::string image_topic_;  // what the app gave; the dock's picker may choose another
  srf_viz::qt::TopicPicker* picker_ = nullptr;
  srf_viz::qt::VizHost* host_ = nullptr;
  std::shared_ptr<State> state_;
  srf_engine::Subscription<srf_engine::msgs::Image> image_;  // while the tab is to be seen
  std::string receiving_;                                    // its topic
  std::string focus_;                                        // the robot shown
  QDockWidget* dock_ = nullptr;
  QTimer* timer_ = nullptr;
  QLabel* status_ = nullptr;
  QLabel* camera_ = nullptr;
  std::array<QLabel*, 2> rates_{};         // jpeg, raw
  std::array<QPushButton*, 2> buttons_{};  // the same
  QLabel* dropped_ = nullptr;
  QLabel* exposure_ = nullptr;
  QLabel* age_ = nullptr;
  QWidget* tab_ = nullptr;
  QTimer* tab_timer_ = nullptr;
  QLabel* now_ = nullptr;
  QLabel* picture_ = nullptr;
  srf_viz::qt::TimeChartView* chart_ = nullptr;
};

// Adds the plugin as "picam" (select it with --plugins …,picam).
void register_qt_plugin(srf_viz::qt::VizPluginRegistry& registry, std::string status_name = "Picam", std::string node = "picam",
                        std::string image_topic = "camera/image_raw/compressed");

}  // namespace picam_srf::viz
