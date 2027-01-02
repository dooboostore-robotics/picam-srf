#include "picam_srf/simulator/hardware/simulated_picam_hardware.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <utility>

#include "srf_simulator/render/gpu_renderer.hpp"

namespace picam_srf::simulator {

namespace srender = srf_simulator::render;

Module Module::hq(double focal_length_mm) {
  return {"imx477", 2.0 * std::atan(6.287 / 2.0 / focal_length_mm) * 180.0 / std::numbers::pi, 4056, 3040};
}

void set_lens(srender::Camera& camera, const Module& module) {
  const double sensor_focal = module.width / 2.0 / std::tan(module.hfov_deg * std::numbers::pi / 360.0);  // sensor pixels
  const double scale = std::max(static_cast<double>(camera.width) / module.width, static_cast<double>(camera.height) / module.height);
  camera.fx = camera.fy = sensor_focal * scale;
  camera.cx = camera.width / 2.0;
  camera.cy = camera.height / 2.0;
}

SimulatedPicamHardware::SimulatedPicamHardware(SimulatedPicamOptions options)
    : srf_simulator::SimPlugin({"picam_srf." + options.module.name, "Raspberry Pi camera " + options.module.name + " (sim)", "1.0", {"CameraMount"}}),
      options_(std::move(options)),
      robot_mesh_(options_.urdf_text.empty() ? std::make_unique<srender::RobotMesh>(options_.urdf_path)
                                             : std::make_unique<srender::RobotMesh>(options_.urdf_text, options_.urdf_dir)) {
  for (const auto& link : options_.hidden_links) robot_mesh_->hide_link(link);
  stats_.camera = options_.module.name + " " + std::to_string(options_.width) + "x" + std::to_string(options_.height) + " (sim)";
}

SimulatedPicamHardware::~SimulatedPicamHardware() {
  detach();
  disconnect();
}

void SimulatedPicamHardware::initialize(srf_simulator::SimHost& host, srf_simulator::RobotSlot& robot) {
  auto* mount = robot.mount<srf_simulator::mounts::CameraMount>();
  if (mount == nullptr) {
    std::fprintf(stderr, "[picam_srf::simulator] the robot has no CameraMount — the camera stays dark\n");
    return;
  }
  attach(*mount, host.world_as<srender::SceneSource>(), &host.world());
}

void SimulatedPicamHardware::attach(srf_simulator::mounts::CameraMount& mount, const srender::SceneSource* scene, const srf_simulator::World* world) {
  mount_ = &mount;
  scene_ = scene;
  world_ = world;
  mount.set_camera_callback(this, [this](double time) { take(time); });
}

void SimulatedPicamHardware::detach() {
  if (mount_ != nullptr) mount_->set_camera_callback(this, {});
  mount_ = nullptr;
}

void SimulatedPicamHardware::connect() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (connected_) return;
    connected_ = true;
  }
  worker_ = std::thread([this] { draw(); });
}

void SimulatedPicamHardware::disconnect() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    connected_ = false;
    job_.reset();
    image_.reset();
  }
  changed_.notify_all();
  if (worker_.joinable()) worker_.join();
}

bool SimulatedPicamHardware::is_connected() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return connected_;
}

void SimulatedPicamHardware::take(double time) {
  if (!is_connected()) return;
  Job job;
  if (scene_ != nullptr) {
    scene_->add_render_instances(job.instances);
  } else if (world_ != nullptr) {
    srender::add_basic_world_instances(*world_, job.instances);
  }
  // The robot on (or, for a drone or a hand-held body, above) the floor, tilted about itself
  const auto base = mount_->base_pose();
  const auto joints = mount_->joint_positions();
  const auto [roll, pitch] = mount_->base_tilt();
  const srender::Pose level = srender::Pose::rpy({base.x, base.y, 0.0}, {0.0, 0.0, base.theta});
  const srender::Pose lift = srender::Pose::translation(0.0, 0.0, mount_->base_height()) * level * srender::Pose::rpy({0.0, 0.0, 0.0}, {roll, pitch, 0.0}) * level.inverse();
  const std::size_t robot = job.instances.size();
  robot_mesh_->add_instances(base, joints, job.instances);
  for (std::size_t i = robot; i < job.instances.size(); ++i) job.instances[i].pose = lift * job.instances[i].pose;

  job.camera.width = options_.width;
  job.camera.height = options_.height;
  set_lens(job.camera, options_.module);
  job.camera.world_from_optical = lift * robot_mesh_->link_pose(options_.link, base, joints);
  job.options.noise = options_.noisy ? 0.008F : 0.0F;
  job.options.seed = ++ticks_;
  job.stamp = time;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!connected_) return;
    if (job_) ++stats_.dropped;
    job_ = std::move(job);
  }
  changed_.notify_all();
}

void SimulatedPicamHardware::draw() {
  srender::Frame frame;
  std::unique_lock<std::mutex> lock(mutex_);
  while (true) {
    changed_.wait(lock, [this] { return !connected_ || job_.has_value(); });
    if (!connected_) return;
    const Job job = std::move(*job_);
    job_.reset();
    lock.unlock();
    srender::render_camera(job.camera, job.instances, options_.lighting, frame, job.options);
    PicamImage image;
    image.width = static_cast<std::uint32_t>(options_.width);
    image.height = static_cast<std::uint32_t>(options_.height);
    image.step = image.width * 3;
    image.data = frame.rgb;
    image.stamp = job.stamp;
    lock.lock();
    if (!connected_) return;
    image_ = std::move(image);
    ++stats_.frames;
    changed_.notify_all();
  }
}

std::optional<PicamImage> SimulatedPicamHardware::wait_image(double timeout) {
  std::unique_lock<std::mutex> lock(mutex_);
  changed_.wait_for(lock, std::chrono::duration<double>(timeout), [this] { return !connected_ || image_.has_value(); });
  return std::exchange(image_, std::nullopt);
}

PicamStats SimulatedPicamHardware::stats() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return stats_;
}

}  // namespace picam_srf::simulator
