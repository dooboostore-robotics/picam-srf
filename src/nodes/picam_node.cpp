#include "picam_srf/nodes/picam_node.hpp"

#include <chrono>
#include <optional>
#include <utility>

#include "picam_srf/frame_encode.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/util/strings.hpp"

namespace picam_srf {

namespace {
enum Kind : std::size_t { kCompressed, kRaw };
constexpr std::array<const char*, 2> kNames{"compressed", "raw"};
constexpr std::array<const char*, 2> kTopics{"/image_raw/compressed", "/image_raw"};  // as ROS camera_ros
constexpr double kReopen = 3.0;  // s without a frame, and between two tries to open the camera
constexpr double kLate = 0.5;    // s; an older image would only mislead whoever steers by it

const srf_engine::msgs::rcl_interfaces::ParameterDescriptor& read_only() {
  static const srf_engine::msgs::rcl_interfaces::ParameterDescriptor descriptor = [] {
    srf_engine::msgs::rcl_interfaces::ParameterDescriptor d;
    d.read_only = true;
    return d;
  }();
  return descriptor;
}
bool positive(double value) { return value > 0.0; }
}  // namespace

PicamNode::PicamNode(srf_engine::Context& context, std::unique_ptr<PicamBaseHardware> camera, std::string name,
                     std::map<std::string, srf_engine::ParamValue> parameters)
    : PicamNode(context, *camera, std::move(name), std::move(parameters)) {
  owned_ = std::move(camera);
}

PicamNode::PicamNode(srf_engine::Context& context, PicamBaseHardware& camera, std::string name, std::map<std::string, srf_engine::ParamValue> parameters)
    : LifecycleNode(context, std::move(name), std::move(parameters)), camera_(camera) {
  const std::string camera_name = declare_parameter<std::string>("camera_name", "camera", read_only()).value();
  for (std::size_t kind = 0; kind < kKinds; ++kind) {
    enabled_[kind] = declare_parameter<bool>(std::string("enable_") + kNames[kind], kind == kCompressed);
    topics_[kind] = declare_parameter<std::string>(std::string(kNames[kind]) + "_topic", camera_name + kTopics[kind], read_only()).value();
  }
  frame_id_ = declare_parameter<std::string>("frame_id", camera_name + "_optical_frame", read_only()).value();
  jpeg_quality_ = declare_parameter<std::int64_t>("jpeg_quality", 70, [](const std::int64_t& value) { return value >= 1 && value <= 100; });
  const double period = declare_parameter<double>("diagnostics_period", 1.0, positive, [this](const double& value) {
    diagnostics_timer_.cancel();
    diagnostics_timer_ = create_timer(value, [this] { publish_diagnostics(); });
  });
  data_timeout_ = declare_parameter<double>("data_timeout", 1.0, positive);
  diagnostics_name_ = declare_parameter<std::string>("diagnostics_name", "Picam");
  reported_at_ = now();
  diagnostics_timer_ = create_timer(period, [this] { publish_diagnostics(); });
  create_wall_timer(0.1, [this] { follow_device(there_, there_ ? "images come" : trouble()); });
  autostart();
}

PicamNode::~PicamNode() { shutdown(); }

PicamNode::CallbackReturn PicamNode::on_configure(const State&) {
  closing_ = false;  // no thread runs yet
  thread_ = std::thread([this] { run(); });
  return CallbackReturn::SUCCESS;
}

PicamNode::CallbackReturn PicamNode::on_activate(const State&) {
  if (there_) return CallbackReturn::SUCCESS;
  set_reason(trouble());
  return CallbackReturn::FAILURE;  // active with the first image
}

PicamNode::CallbackReturn PicamNode::on_cleanup(const State&) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    closing_ = true;
  }
  closed_.notify_all();
  thread_.join();
  camera_.stop();
  there_ = false;
  return CallbackReturn::SUCCESS;
}

std::string PicamNode::trouble() const {
  const std::string why = camera_.stats().trouble;
  return !why.empty() ? why : camera_.is_connected() ? "waiting for the first image" : "opening the camera";
}

void PicamNode::run() {
  const auto closing_within = [this](double seconds) {
    std::unique_lock<std::mutex> lock(mutex_);
    return closed_.wait_for(lock, std::chrono::duration<double>(seconds), [this] { return closing_; });
  };
  const auto camera_alive = [this] {
    std::lock_guard<std::mutex> lock(mutex_);
    counts_.camera_at = now();
  };
  std::uint64_t frames = 0;
  double alive_at = 0.0;  // the last frame, or opening the camera
  bool stuck = false;     // opened again because no frame came: not alive before one does
  while (!closing_within(0.0)) {
    if (!camera_.is_connected()) {
      there_ = false;
      camera_.connect();
      if (!camera_.is_connected()) {
        if (closing_within(kReopen)) return;
        continue;
      }
      alive_at = now();
      if (!stuck) camera_alive();
    }
    std::optional<PicamImage> image;
    if (context().topics().node_active(name()) && (enabled_[kCompressed].value() || enabled_[kRaw].value())) {
      image = camera_.wait_image(0.1);
    } else if (closing_within(0.1)) {
      return;
    }
    const std::uint64_t delivered = camera_.stats().frames;
    if (delivered != frames) {
      frames = delivered;
      alive_at = now();
      stuck = false;
      camera_alive();
      there_ = true;
    } else if (now() - alive_at > kReopen) {
      stuck = true;
      there_ = false;
      camera_.disconnect();  // and connect again, above
    }
    if (there_) follow_device(true, "images come");  // here, not in the timer: the first image goes out too
    if (image) publish_image(std::move(*image));
  }
}

void PicamNode::publish_image(PicamImage image) {
  if (now() - image.stamp > kLate) {
    std::lock_guard<std::mutex> lock(mutex_);
    ++counts_.late;
    return;
  }
  std::array<std::uint64_t, kKinds> sent{};
  const auto send = [&](Kind kind, const char* encoding, std::uint32_t step, std::vector<std::uint8_t> data) {
    srf_engine::msgs::Image message;
    message.header = srf_engine::msgs::Header{image.stamp, frame_id_};
    message.width = image.width;
    message.height = image.height;
    message.encoding = encoding;
    message.step = step;
    message.data = std::move(data);
    publish(topics_[kind], std::move(message), srf_engine::QOS_SENSOR_DATA);
    ++sent[kind];
  };
  if (enabled_[kCompressed].value()) {
    auto jpeg = encode_jpeg_rgb(image.data.data(), static_cast<int>(image.width), static_cast<int>(image.height), static_cast<int>(image.step),
                                static_cast<int>(jpeg_quality_.value()));
    if (!jpeg.empty()) send(kCompressed, "jpeg", 0, std::move(jpeg));
  }
  if (enabled_[kRaw].value()) send(kRaw, "rgb8", image.step, std::move(image.data));
  std::lock_guard<std::mutex> lock(mutex_);
  for (std::size_t kind = 0; kind < kKinds; ++kind) counts_.messages[kind] += sent[kind];
  if (sent[kCompressed] + sent[kRaw] > 0) counts_.image_stamp = image.stamp;
}

void PicamNode::publish_diagnostics() {
  using srf_engine::strings::fixed;
  const PicamStats camera = camera_.stats();
  const bool connected = camera_.is_connected();
  const double time = now();
  Counts counts;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    counts = counts_;
  }
  const double elapsed = time - reported_at_;
  const auto rate = [elapsed](std::uint64_t now_count, std::uint64_t before) {
    return fixed(elapsed > 0.0 ? static_cast<double>(now_count - before) / elapsed : 0.0, 1);
  };

  srf_engine::msgs::DiagnosticStatus status;
  status.name = diagnostics_name_.value();
  status.hardware_id = camera.camera;
  const auto add = [&status](std::string key, std::string value) { status.values.push_back({std::move(key), std::move(value)}); };
  add("connected", connected ? "true" : "false");
  add("camera", camera.camera.empty() ? "-" : camera.camera);
  add("camera_fps", rate(camera.frames, reported_frames_));
  bool all_off = true;
  for (std::size_t kind = 0; kind < kKinds; ++kind) {
    const bool on = enabled_[kind].value();
    all_off = all_off && !on;
    add(std::string(kNames[kind]) + "_rate", on ? rate(counts.messages[kind], reported_.messages[kind]) : "off");
  }
  add("dropped_frames", std::to_string(camera.dropped));
  add("late_frames", std::to_string(counts.late));
  if (camera.exposure_us > 0) {  // a stand-in may not have any
    add("exposure_ms", fixed(camera.exposure_us * 1e-3, 1));
    add("analogue_gain", fixed(camera.analogue_gain, 1));
  }
  if (counts.image_stamp >= 0.0) add("image_age", fixed(time - counts.image_stamp));

  status.level = 1;
  if (!connected && !camera.trouble.empty()) {
    status.level = 2;
    status.message = camera.trouble;
  } else if (counts.camera_at >= 0.0 && time - counts.camera_at > data_timeout_.value()) {
    status.message = "the camera sends no images - check the ribbon cable (it is opened again every few seconds)";
  } else if (!connected) {
    status.level = 2;
    status.message = "opening the camera";
  } else if (counts.late != reported_.late) {
    status.message = "images older than 0.5 s are dropped (late_frames) - the computer is too busy: choose a smaller size or fps";
  } else {
    status.level = 0;
    status.message = all_off ? "connected, everything is off" : "ok";
  }
  reported_ = counts;
  reported_frames_ = camera.frames;
  reported_at_ = time;
  if (status.message != said_) {
    said_ = status.message;
    if (status.level == 0) {
      logger().info("%s: %s", status.name.c_str(), said_.c_str());
    } else {
      logger().warn("%s: %s", status.name.c_str(), said_.c_str());
    }
  }
  srf_engine::msgs::DiagnosticArray array;
  array.header.stamp = time;
  array.status.push_back(std::move(status));
  publish("diagnostics", std::move(array));
}

}  // namespace picam_srf
