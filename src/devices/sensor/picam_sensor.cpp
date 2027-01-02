#include "picam_srf/devices/sensor/picam_sensor.hpp"

#include <optional>
#include <utility>
#include <vector>

#include "picam_srf/frame_encode.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/qos.hpp"

namespace picam_srf {

namespace {
constexpr double kLate = 0.5;  // s; an older image would only mislead whoever steers by it
}

PicamSensor::PicamSensor(srf_engine::Context& context, PicamBaseHardware& camera, Options options) : Sensor(context), camera_(camera), options_(std::move(options)) {}

void PicamSensor::open() {
  std::lock_guard<std::mutex> lock(camera_mutex_);
  camera_.connect();
}

void PicamSensor::close() {
  std::lock_guard<std::mutex> lock(camera_mutex_);
  camera_.disconnect();
}

bool PicamSensor::read(double, double) {
  if (!context().topics().node_active(options_.node) || (!options_.enabled[kCompressed].value() && !options_.enabled[kRaw].value())) return camera_.is_connected();
  std::optional<PicamImage> image;
  {
    std::unique_lock<std::mutex> lock(camera_mutex_, std::try_to_lock);  // it is being opened or closed: next time
    if (!lock || !camera_.is_connected()) return false;
    image = camera_.wait_image(0.0);
  }
  if (image) publish(std::move(*image));
  return true;
}

void PicamSensor::publish(PicamImage image) {
  if (now() - image.stamp > kLate) {
    std::lock_guard<std::mutex> lock(mutex_);
    ++counts_.late;
    return;
  }
  std::array<std::uint64_t, kKinds> sent{};
  const auto send = [&](Kind kind, const char* encoding, std::uint32_t step, std::vector<std::uint8_t> data) {
    srf_engine::msgs::Image message;
    message.header = srf_engine::msgs::Header{image.stamp, options_.frame_id};
    message.width = image.width;
    message.height = image.height;
    message.encoding = encoding;
    message.step = step;
    message.data = std::move(data);
    context().topics().publish(options_.topics[kind], std::move(message), srf_engine::QOS_SENSOR_DATA, options_.node);
    ++sent[kind];
  };
  if (options_.enabled[kCompressed].value()) {
    auto jpeg = encode_jpeg_rgb(image.data.data(), static_cast<int>(image.width), static_cast<int>(image.height), static_cast<int>(image.step),
                                static_cast<int>(options_.jpeg_quality.value()));
    if (!jpeg.empty()) send(kCompressed, "jpeg", 0, std::move(jpeg));
  }
  if (options_.enabled[kRaw].value()) send(kRaw, "rgb8", image.step, std::move(image.data));
  std::lock_guard<std::mutex> lock(mutex_);
  for (std::size_t kind = 0; kind < kKinds; ++kind) counts_.messages[kind] += sent[kind];
  if (sent[kCompressed] + sent[kRaw] > 0) counts_.image_stamp = image.stamp;
}

PicamSensor::Counts PicamSensor::counts() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return counts_;
}

}  // namespace picam_srf
