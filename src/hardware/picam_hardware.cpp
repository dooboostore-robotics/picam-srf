#include "picam_srf/hardware/picam_hardware.hpp"

#include <libcamera/libcamera.h>
#include <sys/mman.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <utility>
#include <vector>

#include "picam_srf/capture_math.hpp"

namespace picam_srf {

namespace {

// libcamera allows one CameraManager in a program: the devices share it. It goes with the last one, so that the next try
// looks for cameras again.
std::mutex manager_mutex;
std::unique_ptr<libcamera::CameraManager> manager;
int manager_users = 0;

libcamera::CameraManager* acquire_manager() {
  std::lock_guard<std::mutex> lock(manager_mutex);
  if (!manager) {
    manager = std::make_unique<libcamera::CameraManager>();
    if (manager->start() != 0) {
      manager.reset();
      return nullptr;
    }
  }
  ++manager_users;
  return manager.get();
}

void release_manager() {
  std::lock_guard<std::mutex> lock(manager_mutex);
  if (--manager_users > 0) return;
  manager->stop();
  manager.reset();
}

std::string model_of(const libcamera::Camera& camera) {
  return std::string(camera.properties().get(libcamera::properties::Model).value_or("camera"));
}

double seconds(std::chrono::system_clock::time_point time) { return std::chrono::duration<double>(time.time_since_epoch()).count(); }

}  // namespace

struct PicamHardware::Impl {
  explicit Impl(Options value) : options(std::move(value)) {}

  std::string open();  // "" = running, otherwise what is wrong
  void close();
  void completed(libcamera::Request* request);  // libcamera's thread
  void lost();                                  // libcamera's thread
  void queue_again(libcamera::Request* request) {
    request->reuse(libcamera::Request::ReuseBuffers);
    camera->queueRequest(request);
  }

  const Options options;

  // The owner's thread
  libcamera::CameraManager* cameras = nullptr;
  std::shared_ptr<libcamera::Camera> camera;
  bool acquired = false;
  bool started = false;
  std::unique_ptr<libcamera::CameraConfiguration> config;
  std::unique_ptr<libcamera::FrameBufferAllocator> allocator;
  struct Mapped {
    void* data;
    std::size_t size;
  };
  std::vector<Mapped> mapped;  // by request cookie
  std::vector<std::unique_ptr<libcamera::Request>> requests;

  std::atomic<bool> connected{false};
  mutable std::mutex mutex;
  std::condition_variable arrived;
  libcamera::Request* ready = nullptr;  // (mutex) the newest frame nobody took; the camera does not get it back until then
  double ready_stamp = 0.0;             // (mutex)
  std::optional<unsigned> sequence;     // (mutex) of the last frame
  PicamStats stats;                     // (mutex)
};

std::string PicamHardware::Impl::open() {
  if (options.width <= 0 || options.height <= 0 || !(options.fps > 0.0)) return "width, height and fps must be above 0";
  cameras = acquire_manager();
  if (cameras == nullptr) return "libcamera does not start - see its messages in the log";
  const auto list = cameras->cameras();
  if (list.empty()) {
    return "no camera found - check the ribbon cable (camera port, right side up), restart the Raspberry Pi, and make sure this user is in the group video";
  }
  const bool number = !options.camera.empty() && options.camera.size() < 4 &&
                      std::all_of(options.camera.begin(), options.camera.end(), [](char c) { return c >= '0' && c <= '9'; });
  if (number) {
    if (const auto index = std::stoul(options.camera); index < list.size()) camera = list[index];
  } else {
    camera = cameras->get(options.camera);
  }
  if (!camera) {
    std::string known;
    for (std::size_t i = 0; i < list.size(); ++i) known += (i == 0 ? "" : ", ") + std::to_string(i) + " = " + model_of(*list[i]) + " (" + list[i]->id() + ")";
    return "camera '" + options.camera + "' not found - there is " + known;
  }
  if (const int error = camera->acquire(); error != 0) {
    return error == -EBUSY ? "the camera is in use by another program - stop that one" : "cannot take the camera: " + std::string(std::strerror(-error));
  }
  acquired = true;

  // The raw stream is only here to choose the sensor mode; no raw frames are captured
  config = camera->generateConfiguration({libcamera::StreamRole::Viewfinder, libcamera::StreamRole::Raw});
  if (!config || config->size() != 2) return model_of(*camera) + " is not a Raspberry Pi camera module on the camera port";
  auto& image = config->at(0);
  image.pixelFormat = libcamera::formats::BGR888;  // libcamera names the bytes from the last one: R G B in memory
  image.size = {static_cast<unsigned>(options.width), static_cast<unsigned>(options.height)};
  auto& raw = config->at(1);
  if (const auto sensor = camera->properties().get(libcamera::properties::PixelArraySize)) {
    std::vector<SensorSize> modes;
    for (const auto& format : raw.formats().pixelformats())
      for (const auto& size : raw.formats().sizes(format)) modes.push_back({size.width, size.height});
    if (const auto mode = full_view_mode(modes, {sensor->width, sensor->height})) raw.size = {mode->width, mode->height};
  }
  const std::string wanted = std::to_string(options.width) + "x" + std::to_string(options.height);
  if (config->validate() == libcamera::CameraConfiguration::Invalid || image.pixelFormat != libcamera::formats::BGR888) {
    return model_of(*camera) + " cannot deliver RGB images of " + wanted + " - choose another width and height";
  }
  if (const int error = camera->configure(config.get()); error != 0) return "cannot set the camera to " + wanted + ": " + std::strerror(-error);

  allocator = std::make_unique<libcamera::FrameBufferAllocator>(camera);
  if (allocator->allocate(image.stream()) <= 0) return "no memory for the images - choose a smaller width and height";
  for (const auto& buffer : allocator->buffers(image.stream())) {
    const auto plane = buffer->planes()[0];  // RGB: one plane
    const std::size_t size = plane.offset + plane.length;
    void* data = mmap(nullptr, size, PROT_READ, MAP_SHARED, plane.fd.get(), 0);
    if (data == MAP_FAILED) return "cannot read the camera's memory: " + std::string(std::strerror(errno));
    mapped.push_back({data, size});
    if (size < plane.offset + static_cast<std::size_t>(image.stride) * image.size.height) return "the camera's image is smaller than it says";
    auto request = camera->createRequest(mapped.size() - 1);
    if (!request || request->addBuffer(image.stream(), buffer.get()) != 0) return "libcamera does not take the image buffers";
    requests.push_back(std::move(request));
  }

  libcamera::ControlList controls(camera->controls());
  const auto frame_time = static_cast<std::int64_t>(1e6 / options.fps);  // µs
  controls.set(libcamera::controls::FrameDurationLimits, libcamera::Span<const std::int64_t, 2>({frame_time, frame_time}));
  if (options.exposure_time > 0) {
    controls.set(libcamera::controls::AeEnable, false);
    controls.set(libcamera::controls::ExposureTime, options.exposure_time);
    controls.set(libcamera::controls::AnalogueGain, static_cast<float>(options.analogue_gain));
  }
  {
    std::lock_guard<std::mutex> lock(mutex);
    sequence.reset();
    stats.camera = model_of(*camera) + " " + image.size.toString() + " (sensor " + raw.size.toString() + ")";
  }
  camera->requestCompleted.connect(this, &Impl::completed);
  camera->disconnected.connect(this, &Impl::lost);
  connected = true;  // before the start: lost() may come any time from there
  if (const int error = camera->start(&controls); error != 0) return "the camera does not start: " + std::string(std::strerror(-error));
  started = true;
  for (const auto& request : requests) camera->queueRequest(request.get());
  return {};
}

void PicamHardware::Impl::close() {
  connected = false;
  if (camera) {
    if (started) camera->stop();  // gives all requests back first
    camera->requestCompleted.disconnect(this);
    camera->disconnected.disconnect(this);
  }
  started = false;
  {
    std::lock_guard<std::mutex> lock(mutex);
    ready = nullptr;
  }
  requests.clear();
  for (const auto& [data, size] : mapped) munmap(data, size);
  mapped.clear();
  allocator.reset();
  config.reset();
  if (acquired) camera->release();
  acquired = false;
  camera.reset();
  if (cameras != nullptr) release_manager();
  cameras = nullptr;
}

void PicamHardware::Impl::completed(libcamera::Request* request) {
  if (request->status() == libcamera::Request::RequestCancelled) return;  // stopping
  const auto steady = std::chrono::steady_clock::now();
  const auto system = std::chrono::system_clock::now();
  const auto& frame = request->buffers().begin()->second->metadata();
  const auto& metadata = request->metadata();
  // The kernel stamps with CLOCK_MONOTONIC = steady_clock. libcamera's documentation says CLOCK_BOOTTIME: the same as long as
  // the computer never sleeps, and a Raspberry Pi does not.
  const auto taken = metadata.get(libcamera::controls::SensorTimestamp).value_or(static_cast<std::int64_t>(frame.timestamp));
  const double stamp = to_system_time(taken, std::chrono::duration_cast<std::chrono::nanoseconds>(steady.time_since_epoch()).count(), seconds(system));
  libcamera::Request* back = request;
  {
    std::lock_guard<std::mutex> lock(mutex);
    if (sequence && frame.sequence > *sequence) stats.dropped += frame.sequence - *sequence - 1;
    sequence = frame.sequence;
    if (frame.status == libcamera::FrameMetadata::FrameSuccess) {
      ++stats.frames;
      stats.exposure_us = metadata.get(libcamera::controls::ExposureTime).value_or(0);
      stats.analogue_gain = metadata.get(libcamera::controls::AnalogueGain).value_or(0.0F);
      back = std::exchange(ready, request);
      ready_stamp = stamp;
    }
  }
  arrived.notify_one();
  if (back != nullptr && connected) queue_again(back);  // not while close() stops the camera
}

void PicamHardware::Impl::lost() {
  {
    std::lock_guard<std::mutex> lock(mutex);
    stats.trouble = "the camera was disconnected";
  }
  connected = false;
  arrived.notify_one();
}

PicamHardware::PicamHardware() : PicamHardware(Options{}) {}

PicamHardware::PicamHardware(Options options) : impl_(std::make_unique<Impl>(std::move(options))) {}

PicamHardware::~PicamHardware() { impl_->close(); }

void PicamHardware::connect() {
  if (impl_->connected) return;
  impl_->close();  // what is left of a lost camera
  std::string trouble = impl_->open();
  if (!trouble.empty()) impl_->close();
  std::lock_guard<std::mutex> lock(impl_->mutex);
  impl_->stats.trouble = std::move(trouble);
}

void PicamHardware::disconnect() { impl_->close(); }

bool PicamHardware::is_connected() const { return impl_->connected; }

std::optional<PicamImage> PicamHardware::wait_image(double timeout) {
  libcamera::Request* request = nullptr;
  PicamImage image;
  {
    std::unique_lock<std::mutex> lock(impl_->mutex);
    impl_->arrived.wait_for(lock, std::chrono::duration<double>(timeout), [this] { return impl_->ready != nullptr || !impl_->connected; });
    if (!impl_->connected || impl_->ready == nullptr) return std::nullopt;
    request = std::exchange(impl_->ready, nullptr);
    image.stamp = impl_->ready_stamp;
  }
  const auto& [stream, buffer] = *request->buffers().begin();
  const auto& format = stream->configuration();
  image.width = format.size.width;
  image.height = format.size.height;
  image.step = format.stride;
  const auto* first = static_cast<const std::uint8_t*>(impl_->mapped[request->cookie()].data) + buffer->planes()[0].offset;
  image.data.assign(first, first + static_cast<std::size_t>(format.stride) * format.size.height);
  impl_->queue_again(request);
  return image;
}

PicamStats PicamHardware::stats() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->stats;
}

}  // namespace picam_srf
