#include "picam_srf_qt_plugin.hpp"

#include <QDockWidget>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QInputDialog>
#include <QLabel>
#include <QMainWindow>
#include <QPixmap>
#include <QPushButton>
#include <QStatusBar>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <utility>
#include <variant>
#include <vector>

#include "core/picam_report.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/time_chart.hpp"
#include "srf_viz/qt/topic_picker.hpp"
#include "srf_viz/qt/background.hpp"
#include "srf_viz/qt/viz_model.hpp"
#include "srf_viz/qt/translator.hpp"

namespace picam_srf::viz {

using srf_viz::qt::TimeChartView;

namespace {

using Clock = std::chrono::steady_clock;
constexpr auto kNoData = std::chrono::seconds(3);
constexpr double kNone = std::numeric_limits<double>::quiet_NaN();
enum Cell : std::size_t { kFps, kAge, kSize, kExposure };

double number(const srf_engine::msgs::DiagnosticStatus& status, const char* key) {
  const std::string text = value(status, key);
  return text == "-" || text == "off" ? kNone : std::atof(text.c_str());
}

QPixmap decode(const srf_engine::msgs::Image& image) {
  QPixmap out;
  if (image.encoding == "jpeg") {
    out.loadFromData(image.data.data(), static_cast<unsigned>(image.data.size()), "JPEG");
  } else if (image.encoding == "rgb8" && image.step >= image.width * 3 && image.data.size() >= std::size_t{image.step} * image.height) {
    out = QPixmap::fromImage(QImage(image.data.data(), static_cast<int>(image.width), static_cast<int>(image.height), static_cast<int>(image.step), QImage::Format_RGB888));
  }
  return out;
}

QLabel* add_row(QGridLayout& grid, QWidget* panel, const char* label) {
  const int row = grid.rowCount();
  grid.addWidget(srf_viz::qt::say(new QLabel(panel), label), row, 0);
  auto* value = new QLabel("-", panel);
  value->setTextInteractionFlags(Qt::TextSelectableByMouse);
  value->setWordWrap(true);
  grid.addWidget(value, row, 1);
  return value;
}

const char* level_color(int level) { return level <= 0 ? "#54d18c" : level == 1 ? "#ffb36b" : "#ff6b6b"; }

}  // namespace

// Written by the subscription callbacks (engine threads), read by the Qt timers.
struct PicamQtPlugin::State {
  std::mutex mutex;
  std::optional<srf_engine::msgs::DiagnosticStatus> status;
  Clock::time_point at{};
  std::optional<srf_engine::msgs::Image> image;  // the newest one not shown yet
  Clock::time_point image_at{};
  std::uint64_t images = 0;                // since counted_at
  std::optional<double> counted_at;        // stamp of the last status while pictures are received
  bool receiving = false;
  std::shared_ptr<srf_viz::core::TimeChart> chart = std::make_shared<srf_viz::core::TimeChart>();

  State() {
    constexpr std::uint32_t kPlain = 0xcdd6e4;
    chart->add_cell({.title = srf_viz::i18n::tr_later("picam-srf.picam.images_per_second"), .unit = "fps", .lines = {{srf_viz::i18n::tr_later("picam-srf.common.camera"), kPlain}, {srf_viz::i18n::tr_later("picam-srf.common.sent"), 0xf0b35a}, {srf_viz::i18n::tr_later("picam-srf.picam.received_here"), 0x2fa8b5}}, .gap = 3.0, .min_range = 10.0, .floor = 0.0, .digits = 1});
    chart->add_cell({.title = srf_viz::i18n::tr_later("picam-srf.picam.image_age_on_the_robot"), .unit = "ms", .lines = {{"", kPlain}}, .gap = 3.0, .min_range = 50.0, .floor = 0.0, .digits = 0});
    chart->add_cell({.title = srf_viz::i18n::tr_later("picam-srf.picam.size_of_one_image"), .unit = "KB", .lines = {{"", kPlain}}, .gap = 1.0, .min_range = 10.0, .floor = 0.0, .digits = 1});
    chart->add_cell({.title = srf_viz::i18n::tr_later("picam-srf.common.exposure"), .unit = "ms", .lines = {{"", kPlain}}, .gap = 3.0, .min_range = 5.0, .floor = 0.0, .digits = 1, .optional = true});
  }
  std::optional<srf_engine::msgs::DiagnosticStatus> current() {  // not older than 3 s
    std::lock_guard<std::mutex> lock(mutex);
    return status && Clock::now() - at <= kNoData ? status : std::nullopt;
  }
  void forget() {
    std::lock_guard<std::mutex> lock(mutex);
    status.reset();
    image.reset();
    image_at = {};
    counted_at.reset();
    chart->clear();
  }
  void on_status(double stamp, const srf_engine::msgs::DiagnosticStatus& next) {
    double got = kNone;
    {
      std::lock_guard<std::mutex> lock(mutex);
      status = next;
      at = Clock::now();
      if (receiving && counted_at && stamp > *counted_at) got = static_cast<double>(images) / (stamp - *counted_at);
      images = 0;
      counted_at = receiving ? std::optional(stamp) : std::nullopt;
    }
    double sent = kNone;
    for (const auto& stream : kStreams)
      if (sent != sent) sent = number(next, stream.rate);
    const double wall = TimeChartView::now();
    chart->push(kFps, stamp, {number(next, "camera_fps"), sent, got}, wall);
    chart->push(kAge, stamp, {number(next, "image_age") * 1000.0}, wall);
    chart->push(kExposure, stamp, {number(next, "exposure_ms")}, wall);
  }
  void on_image(const srf_engine::msgs::Image& next) {
    chart->push(kSize, next.header.stamp, {static_cast<double>(next.data.size()) / 1024.0}, TimeChartView::now());
    std::lock_guard<std::mutex> lock(mutex);
    image = next;
    image_at = Clock::now();
    ++images;
  }
};

PicamQtPlugin::PicamQtPlugin(std::string status_name, std::string node, std::string image_topic)
    : VizPlugin({"picam", "Picam", "1.0", {"diagnostics"}}),
      status_name_(std::move(status_name)),
      node_(std::move(node)),
      image_topic_(std::move(image_topic)),
      state_(std::make_shared<State>()) {}

void PicamQtPlugin::toggle(std::size_t stream) {
  const auto status = state_->current();
  const bool on = status && value(*status, kStreams[stream].rate, "off") != "off";
  srf_viz::qt::run_in_background(dock_, [&model = host_->model(), node = node_, stream, on] {
    if (std::string error; !model.set_parameters(node, {{kStreams[stream].parameter, srf_engine::ParamValue{!on}}}, error)) throw std::runtime_error(error);
    return true;
  }, [this, stream, on](std::optional<bool> ok, const std::string& error) {
    host_->window().statusBar()->showMessage(
        QString("%1: %2").arg(QObject::tr(kStreams[stream].panel), ok ? (!on ? QObject::tr("picam-srf.picam.on") : QObject::tr("picam-srf.picam.off")) : QString::fromStdString(error)), 4000);
  });
}

void PicamQtPlugin::ask_quality() {
  if (std::exchange(asking_quality_, true)) return;  // 두 번 눌러도 창은 하나
  srf_viz::qt::run_in_background(dock_, [&model = host_->model(), node = node_] { return model.get_parameter(node, "jpeg_quality"); },
                                 [this, robot = host_->model().focus_robot()](std::optional<std::optional<srf_engine::ParamValue>> now, const std::string&) {
    asking_quality_ = false;
    if (robot != host_->model().focus_robot()) return;  // 묻는 사이에 다른 로봇을 본다: 그 로봇에게 앞 로봇의 값을 보내지 않는다
    const auto* quality = now && *now ? std::get_if<std::int64_t>(&**now) : nullptr;
    bool ok = false;
    const int value = QInputDialog::getInt(dock_, QObject::tr("picam-srf.picam.jpeg_quality"), QString("%1 jpeg_quality (1 – 100)").arg(QString::fromStdString(node_)),
                                           quality != nullptr ? static_cast<int>(*quality) : 70, 1, 100, 1, &ok);
    if (ok) set_quality(value);
  });
}

void PicamQtPlugin::set_quality(int value) {
  srf_viz::qt::run_in_background(dock_, [&model = host_->model(), node = node_, value] {
    if (std::string error; !model.set_parameters(node, {{"jpeg_quality", srf_engine::ParamValue{std::int64_t{value}}}}, error)) throw std::runtime_error(error);
    return true;
  }, [this, value](std::optional<bool> set, const std::string& error) {
    host_->window().statusBar()->showMessage(QObject::tr("picam-srf.picam.jpeg_quality_2").arg(set ? QString::number(value) : QString::fromStdString(error)), 4000);
  });
}

void PicamQtPlugin::initialize(srf_viz::qt::VizHost& host) {
  host_ = &host;
  host.model().node().subscribe<srf_engine::msgs::DiagnosticArray>(
      "diagnostics",
      [state = state_, name = status_name_, model = &host.model()](const srf_engine::msgs::DiagnosticArray& array) {
        if (!model->from_focus()) return;  // 로봇 여럿: 창 아래 "보는 로봇" 의 보드 · 장치만
        for (const auto& status : array.status) {
          if (status.name == name) state->on_status(array.header.stamp, status);
        }
      },
      srf_engine::QOS_DEFAULT);
  add_dock();
  add_tab();
  timer_ = new QTimer(dock_);
  QObject::connect(timer_, &QTimer::timeout, dock_, [this] { refresh(); });
  timer_->start(200);
  tab_timer_ = new QTimer(tab_);
  QObject::connect(tab_timer_, &QTimer::timeout, tab_, [this] { refresh_tab(); });
  tab_timer_->start(33);
  refresh();
}

void PicamQtPlugin::add_dock() {
  dock_ = new QDockWidget("Picam", &host_->window());
  dock_->setObjectName("picamDock");
  dock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea | Qt::BottomDockWidgetArea);
  dock_->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetClosable);
  auto* panel = new QWidget(dock_);
  auto* grid = new QGridLayout(panel);
  grid->setContentsMargins(8, 8, 8, 8);
  grid->setHorizontalSpacing(8);
  grid->setVerticalSpacing(3);
  status_ = add_row(*grid, panel, srf_viz::i18n::tr_later("picam-srf.picam.status"));
  camera_ = add_row(*grid, panel, srf_viz::i18n::tr_later("picam-srf.common.camera"));
  for (std::size_t i = 0; i < kStreams.size(); ++i) rates_[i] = add_row(*grid, panel, kStreams[i].panel);
  dropped_ = add_row(*grid, panel, srf_viz::i18n::tr_later("picam-srf.common.dropped"));
  exposure_ = add_row(*grid, panel, srf_viz::i18n::tr_later("picam-srf.common.exposure"));
  age_ = add_row(*grid, panel, srf_viz::i18n::tr_later("picam-srf.common.image_age"));
  picker_ = new srf_viz::qt::TopicPicker(host_->model(), {srf_viz::i18n::tr_later("picam-srf.picam.image_topic"), "sensor_msgs/Image", QString::fromStdString(image_topic_), "picam.image"}, panel);
  QObject::connect(picker_, &srf_viz::qt::TopicPicker::changed, dock_, [this](const QString& topic) {
    (void)topic;
    state_->chart->clear();  // refresh_tab() listens to the other one
  });
  grid->addWidget(picker_, grid->rowCount(), 0, 1, 2);
  // Topics on/off: the node's parameters; the state comes back with the next diagnostics (~1 s)
  auto* buttons = new QHBoxLayout;
  for (std::size_t i = 0; i < kStreams.size(); ++i) {
    buttons_[i] = srf_viz::qt::say(new QPushButton(panel), kStreams[i].panel);
    srf_viz::qt::on_language(buttons_[i], [this, i] { buttons_[i]->setToolTip(QObject::tr("picam-srf.picam.parameter").arg(QString::fromStdString(node_), kStreams[i].parameter)); });
    QObject::connect(buttons_[i], &QPushButton::clicked, dock_, [this, i] { toggle(i); });
    buttons->addWidget(buttons_[i]);
  }
  auto* quality = srf_viz::qt::say(new QPushButton(panel), "picam-srf.picam.jpeg_quality");
  srf_viz::qt::on_language(quality, [this, quality] { quality->setToolTip(QObject::tr("picam-srf.picam.parameter").arg(QString::fromStdString(node_), "jpeg_quality")); });
  QObject::connect(quality, &QPushButton::clicked, dock_, [this] { ask_quality(); });
  buttons->addWidget(quality);
  grid->addLayout(buttons, grid->rowCount(), 0, 1, 2);
  grid->setColumnStretch(1, 1);
  grid->setRowStretch(grid->rowCount(), 1);  // rows at the top, not spread over the dock
  dock_->setWidget(panel);
  host_->add_dock(dock_, Qt::RightDockWidgetArea);
}

void PicamQtPlugin::add_tab() {
  tab_ = new QWidget;
  auto* column = new QVBoxLayout(tab_);
  column->setContentsMargins(0, 0, 0, 0);
  column->setSpacing(0);
  auto* bar = new QFrame(tab_);
  bar->setObjectName("deviceBar");
  bar->setStyleSheet("#deviceBar { background: #121821; border-bottom: 1px solid #263041; } #deviceBar QLabel { background: transparent; color: #8e9bb0; font-size: 12px; }");
  auto* tools = new QHBoxLayout(bar);
  tools->setContentsMargins(12, 6, 12, 6);
  tools->setSpacing(14);
  auto* title = new QLabel("<b style='color:#e8eef8'>Picam</b>", bar);
  now_ = new QLabel(bar);
  now_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  tools->addWidget(title);
  tools->addWidget(now_, 1);
  auto* content = new QHBoxLayout;
  content->setContentsMargins(0, 0, 0, 0);
  content->setSpacing(0);
  picture_ = new QLabel(tab_);
  picture_->setAlignment(Qt::AlignCenter);
  picture_->setWordWrap(true);
  picture_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);  // a big picture must not push the window
  picture_->setStyleSheet("background: #000; color: #a9b5c7; font-size: 13px; padding: 12px;");
  chart_ = new TimeChartView(state_->chart, tab_);
  tools->addWidget(chart_->controls());
  content->addWidget(picture_, 3);
  content->addWidget(chart_, 2);
  column->addWidget(bar);
  column->addLayout(content, 1);
  host_->add_tab(tab_, "Picam");
}

void PicamQtPlugin::shutdown() {
  if (timer_ != nullptr) timer_->stop();
  if (tab_timer_ != nullptr) tab_timer_->stop();
  image_.cancel();
}

void PicamQtPlugin::receive(const std::string& topic) {
  if (topic == receiving_) return;
  receiving_ = topic;
  image_.cancel();
  {
    std::lock_guard<std::mutex> lock(state_->mutex);
    state_->receiving = !topic.empty();
    state_->counted_at.reset();
  }
  if (topic.empty()) return;
  image_ = host_->model().node().subscribe<srf_engine::msgs::Image>(
      topic,
      [state = state_, model = &host_->model()](const srf_engine::msgs::Image& image) {
        if (model->from_focus()) state->on_image(image);
      },
      srf_engine::QOS_SENSOR_DATA);
}

void PicamQtPlugin::refresh_tab() {
  const auto status = state_->current();
  // Pictures are heavy on Wi-Fi: received only while the tab is to be seen, the jpeg first
  const auto on = [&status](const char* rate) { return status && value(*status, rate, "off") != "off"; };
  const std::string topic = picker_->topic().toStdString();
  const std::string raw_topic = topic.ends_with("/compressed") ? topic.substr(0, topic.size() - 11) : topic;
  receive(!tab_->isVisible() ? "" : on("compressed_rate") ? topic : on("raw_rate") ? raw_topic : "");
  if (!tab_->isVisible()) return;
  std::optional<srf_engine::msgs::Image> image;
  bool old = true;
  {
    std::lock_guard<std::mutex> lock(state_->mutex);
    image.swap(state_->image);
    old = Clock::now() - state_->image_at > kNoData;
  }
  std::string reason = trouble(status, status_name_, node_);
  if (!receiving_.empty() && old && reason.empty()) {
    reason = picker_->available() == false && receiving_ == topic ? srf_viz::i18n::text("picam-srf.picam.nobody_publishes_now_choose_another", topic.c_str(), "Picam") : std::string(srf_viz::tr("picam-srf.picam.waiting_for_a_picture"));
  }
  if (!receiving_.empty() && !old && status) reason.clear();
  if (!reason.empty()) {
    picture_->setText(QString::fromStdString(reason));
  } else if (image) {
    if (const QPixmap picture = decode(*image); !picture.isNull()) picture_->setPixmap(picture.scaled(picture_->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
    now_->setText(QString("%1 · %2×%3%4").arg(QString::fromStdString(status->message).toHtmlEscaped()).arg(image->width).arg(image->height).arg(image->encoding == "jpeg" ? "" : " · raw"));
  }
  if (!status) now_->clear();
}

void PicamQtPlugin::refresh() {
  if (const std::string focus = host_->model().focus_robot(); focus != focus_) {  // several robots: show the one in focus
    focus_ = focus;
    state_->forget();
  }
  const auto status = state_->current();
  if (!status) {
    status_->setText("<span style='color:#8e9bb0'>" + QObject::tr("picam-srf.picam.no_data").arg(QString::fromStdString(status_name_).toHtmlEscaped()) + "</span>");
    for (QLabel* label : rates_) label->setText("-");
    for (QLabel* label : {camera_, dropped_, exposure_, age_}) label->setText("-");
    return;
  }
  const auto get = [&status](const char* key) { return QString::fromStdString(value(*status, key)); };
  status_->setText(QString("<span style='color:%1'>%2</span>")
                       .arg(level_color(status->level), QString::fromStdString(status->message.empty() ? "-" : status->message).toHtmlEscaped()));
  for (std::size_t i = 0; i < kStreams.size(); ++i) {
    const QString rate = get(kStreams[i].rate);
    rates_[i]->setText(rate == "off" ? QObject::tr("picam-srf.picam.off") : QString("<b>%1 Hz</b>").arg(rate));
    buttons_[i]->setText((rate == "off" ? QObject::tr("picam-srf.picam.on_2") : QObject::tr("picam-srf.picam.off_2")).arg(QObject::tr(kStreams[i].panel)));
  }
  camera_->setText(QString("<b>%1 · %2 fps</b>").arg(get("camera").toHtmlEscaped(), get("camera_fps")));
  dropped_->setText(QObject::tr("picam-srf.picam.late").arg(get("dropped_frames"), get("late_frames")));
  exposure_->setText(QObject::tr("picam-srf.picam.ms_gain").arg(get("exposure_ms"), get("analogue_gain")));
  age_->setText(QObject::tr("picam-srf.picam.s_connected").arg(get("image_age"), get("connected")));
}

void register_qt_plugin(srf_viz::qt::VizPluginRegistry& registry, std::string status_name, std::string node, std::string image_topic) {
  registry.add("picam", [status_name, node, image_topic] { return std::make_unique<PicamQtPlugin>(status_name, node, image_topic); });
}

}  // namespace picam_srf::viz
