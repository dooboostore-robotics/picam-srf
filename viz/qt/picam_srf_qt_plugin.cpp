#include "picam_srf_qt_plugin.hpp"

#include <QDockWidget>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QPixmap>
#include <QPushButton>
#include <QStatusBar>
#include <QTimer>
#include <QWidget>

#include <array>
#include <chrono>
#include <map>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace picam_srf::viz {

namespace {

using Clock = std::chrono::steady_clock;
constexpr auto kNoData = std::chrono::seconds(3);

struct Stream {
  const char* rate;       // in diagnostics ("off" when switched off)
  const char* parameter;  // of the node
  const char* label;
};
constexpr std::array<Stream, 2> kStreams{{{"compressed_rate", "enable_compressed", "jpeg"}, {"raw_rate", "enable_raw", "raw"}}};

QString value(const std::map<std::string, std::string>& values, const std::string& key) {
  const auto found = values.find(key);
  return found == values.end() ? QString("-") : QString::fromStdString(found->second);
}

const char* level_color(int level) { return level <= 0 ? "#54d18c" : level == 1 ? "#ffb36b" : "#ff6b6b"; }

}  // namespace

// Written by the subscription callbacks (engine threads), read by the Qt timer.
struct PicamQtPlugin::State {
  std::mutex mutex;
  std::optional<srf_engine::msgs::DiagnosticStatus> status;
  Clock::time_point at{};
  std::vector<std::uint8_t> jpeg;  // the newest one not shown yet
  Clock::time_point jpeg_at{};
};

PicamQtPlugin::PicamQtPlugin(std::string status_name, std::string node, std::string image_topic)
    : VizPlugin({"picam", "Picam", "1.0", {"diagnostics"}}),
      status_name_(std::move(status_name)),
      node_(std::move(node)),
      image_topic_(std::move(image_topic)),
      state_(std::make_shared<State>()) {}

void PicamQtPlugin::toggle(std::size_t stream) {
  bool on = false;
  {
    std::lock_guard<std::mutex> lock(state_->mutex);
    if (state_->status)
      for (const auto& entry : state_->status->values)
        if (entry.key == kStreams[stream].rate) on = entry.value != "off";
  }
  std::string error;
  const bool ok = host_->model().set_parameters(node_, {{kStreams[stream].parameter, srf_engine::ParamValue{!on}}}, error);
  host_->window().statusBar()->showMessage(
      QString("%1: %2").arg(kStreams[stream].parameter, ok ? QString(!on ? "on" : "off") : QString::fromStdString(error)), 4000);
}

void PicamQtPlugin::initialize(srf_viz::qt::VizHost& host) {
  host_ = &host;
  host.model().node().subscribe<srf_engine::msgs::DiagnosticArray>(
      "diagnostics",
      [state = state_, name = status_name_, model = &host.model()](const srf_engine::msgs::DiagnosticArray& array) {
        if (!model->from_focus()) return;  // 로봇 여럿: 창 아래 "보는 로봇" 의 보드 · 장치만
        for (const auto& status : array.status) {
          if (status.name != name) continue;
          std::lock_guard<std::mutex> lock(state->mutex);
          state->status = status;
          state->at = Clock::now();
        }
      },
      srf_engine::QOS_DEFAULT);

  dock_ = new QDockWidget("Picam", &host.window());
  dock_->setObjectName("picamDock");
  dock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea | Qt::BottomDockWidgetArea);
  dock_->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetClosable);
  auto* panel = new QWidget(dock_);
  auto* grid = new QGridLayout(panel);
  grid->setContentsMargins(8, 8, 8, 8);
  grid->setHorizontalSpacing(8);
  grid->setVerticalSpacing(3);
  const auto add_row = [&](const char* label, QLabel*& target) {
    const int row = grid->rowCount();
    grid->addWidget(new QLabel(label, panel), row, 0);
    target = new QLabel("-", panel);
    target->setTextInteractionFlags(Qt::TextSelectableByMouse);
    target->setWordWrap(true);
    grid->addWidget(target, row, 1);
  };
  add_row("status", status_);
  add_row("camera", camera_);
  for (std::size_t i = 0; i < kStreams.size(); ++i) add_row(kStreams[i].label, rates_[i]);
  add_row("dropped", dropped_);
  add_row("exposure", exposure_);
  add_row("image age", age_);
  // Topics on/off: the node's parameters; the state comes back with the next diagnostics (~1 s)
  auto* buttons = new QHBoxLayout;
  for (std::size_t i = 0; i < kStreams.size(); ++i) {
    buttons_[i] = new QPushButton(kStreams[i].label, panel);
    buttons_[i]->setToolTip(QString("%1 parameter %2").arg(QString::fromStdString(node_), kStreams[i].parameter));
    QObject::connect(buttons_[i], &QPushButton::clicked, dock_, [this, i] { toggle(i); });
    buttons->addWidget(buttons_[i]);
  }
  grid->addLayout(buttons, grid->rowCount(), 0, 1, 2);
  picture_ = new QLabel(panel);
  picture_->setAlignment(Qt::AlignCenter);
  picture_->setFixedHeight(180);
  picture_->setStyleSheet("background: #000; color: #8e9bb0;");
  grid->addWidget(picture_, grid->rowCount(), 0, 1, 2);
  grid->setColumnStretch(1, 1);
  grid->setRowStretch(grid->rowCount(), 1);  // rows at the top, not spread over the dock
  dock_->setWidget(panel);
  host.add_dock(dock_, Qt::RightDockWidgetArea);

  timer_ = new QTimer(dock_);
  QObject::connect(timer_, &QTimer::timeout, dock_, [this] { refresh(); });
  timer_->start(200);
  refresh();
}

void PicamQtPlugin::shutdown() {
  if (timer_ != nullptr) timer_->stop();
  image_.cancel();
}

void PicamQtPlugin::show_picture() {
  // Pictures are heavy on Wi-Fi: they are received only while somebody can see them
  if (const bool wanted = picture_->isVisible(); wanted != receiving_) {
    receiving_ = wanted;
    image_.cancel();
    if (wanted) {
      image_ = host_->model().node().subscribe<srf_engine::msgs::Image>(
          image_topic_,
          [state = state_, model = &host_->model()](const srf_engine::msgs::Image& image) {
            if (!model->from_focus() || image.encoding != "jpeg") return;
            std::lock_guard<std::mutex> lock(state->mutex);
            state->jpeg = image.data;
            state->jpeg_at = Clock::now();
          },
          srf_engine::QOS_SENSOR_DATA);
    }
  }
  std::vector<std::uint8_t> jpeg;
  bool old = true;
  {
    std::lock_guard<std::mutex> lock(state_->mutex);
    jpeg.swap(state_->jpeg);
    old = Clock::now() - state_->jpeg_at > kNoData;
  }
  if (QPixmap picture; !jpeg.empty() && picture.loadFromData(jpeg.data(), static_cast<unsigned>(jpeg.size()), "JPEG")) {
    picture_->setPixmap(picture.scaled(picture_->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
  } else if (old) {
    picture_->setText(QString("no picture (%1)").arg(QString::fromStdString(image_topic_)));
  }
}

void PicamQtPlugin::refresh() {
  show_picture();
  std::optional<srf_engine::msgs::DiagnosticStatus> status;
  bool stale = true;
  {
    std::lock_guard<std::mutex> lock(state_->mutex);
    status = state_->status;
    stale = !status || Clock::now() - state_->at > kNoData;
  }
  if (stale) {
    status_->setText(QString("<span style='color:#8e9bb0'>no data (%1)</span>").arg(QString::fromStdString(status_name_).toHtmlEscaped()));
    for (QLabel* label : rates_) label->setText("-");
    for (QLabel* label : {camera_, dropped_, exposure_, age_}) label->setText("-");
    return;
  }
  std::map<std::string, std::string> values;
  for (const auto& entry : status->values) values[entry.key] = entry.value;
  status_->setText(QString("<span style='color:%1'>%2</span>")
                       .arg(level_color(status->level), QString::fromStdString(status->message.empty() ? "-" : status->message).toHtmlEscaped()));
  for (std::size_t i = 0; i < kStreams.size(); ++i) {
    const QString rate = value(values, kStreams[i].rate);
    rates_[i]->setText(rate == "off" ? rate : QString("<b>%1 Hz</b>").arg(rate));
    buttons_[i]->setText(QString("%1 %2").arg(kStreams[i].label, rate == "off" ? "on" : "off"));
  }
  camera_->setText(QString("<b>%1 · %2 fps</b>").arg(value(values, "camera").toHtmlEscaped(), value(values, "camera_fps")));
  dropped_->setText(QString("%1 · late %2").arg(value(values, "dropped_frames"), value(values, "late_frames")));
  exposure_->setText(QString("%1 ms · gain %2").arg(value(values, "exposure_ms"), value(values, "analogue_gain")));
  age_->setText(QString("%1 s · connected %2").arg(value(values, "image_age"), value(values, "connected")));
}

void register_qt_plugin(srf_viz::qt::VizPluginRegistry& registry, std::string status_name, std::string node, std::string image_topic) {
  registry.add("picam", [status_name, node, image_topic] { return std::make_unique<PicamQtPlugin>(status_name, node, image_topic); });
}

}  // namespace picam_srf::viz
