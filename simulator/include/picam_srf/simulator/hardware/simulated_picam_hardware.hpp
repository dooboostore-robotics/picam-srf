#pragma once
// A simulated Raspberry Pi camera: the same PicamBaseHardware interface as the real device, fed by srf-simulator, so that the same
// PicamNode runs on it.
//   - As a simulator plugin (srf_simulator::SimPlugin) it finds the robot's CameraMount and the world's SceneSource, or a tool
//     can attach() them directly. At each camera tick (simulation thread) it copies the scene and queues a render job;
//     a worker thread draws it. When drawing falls behind, only the newest job is drawn.
//   - The robot itself is drawn from its URDF meshes (joint FK), so an arm shows up in the picture.
//   - The tick, and with it the frame rate, is the robot's (CameraMount).
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "picam_srf/hardware/picam_base_hardware.hpp"
#include "srf_simulator/mounts/camera_mount.hpp"
#include "srf_simulator/render/scene_renderer.hpp"
#include "srf_simulator/render/scene_source.hpp"
#include "srf_simulator/sim_plugin.hpp"

namespace picam_srf::simulator {

// Lens and sensor of a camera module: the horizontal field of view of the whole sensor (degrees) and its pixels, as Raspberry
// Pi publishes them (raspberrypi.com/documentation › Camera › Hardware specifications; Module 1: the same table before it was
// retired). The vertical angle follows from the shape of the sensor and is within 3 degrees of the published one.
struct Module {
  std::string name;
  double hfov_deg = 0.0;
  int width = 0, height = 0;

  static Module v1() { return {"ov5647", 53.50, 2592, 1944}; }
  static Module v2() { return {"imx219", 62.2, 3280, 2464}; }
  static Module v3() { return {"imx708", 66.0, 4608, 2592}; }
  static Module v3_wide() { return {"imx708_wide", 102.0, 4608, 2592}; }  // its lens bends straight lines; this one does not
  static Module hq(double focal_length_mm);                               // any C/CS lens on the 6.287 mm wide sensor
};

// Pinhole for an image of this size. Like the real camera, an image of another shape than the sensor's loses its sides (or its
// top and bottom), nothing is squeezed: Module 3 (16:9) at 640x480 sees 52 degrees, not 66.
void set_lens(srf_simulator::render::Camera& camera, const Module& module);

struct SimulatedPicamOptions {
  Module module = Module::v2();
  int width = 640;  // as PicamHardware::Options
  int height = 480;
  std::string urdf_path;                      // robot description (meshes + the camera's link)
  std::string urdf_text, urdf_dir;            // or the description text + the folder its mesh paths are relative to (used when urdf_text is set)
  std::string link = "camera_optical_frame";  // URDF link of the lens (PicamNode's frame_id)
  std::vector<std::string> hidden_links;      // URDF display-only links the real camera never sees
  bool noisy = true;                          // pixel noise, as the simulated RealSense has it (not measured on a Raspberry Pi camera)
  srf_simulator::render::Lighting lighting;
};

class SimulatedPicamHardware final : public PicamBaseHardware, public srf_simulator::SimPlugin {
 public:
  explicit SimulatedPicamHardware(SimulatedPicamOptions options);
  ~SimulatedPicamHardware() override;
  SimulatedPicamHardware(const SimulatedPicamHardware&) = delete;
  SimulatedPicamHardware& operator=(const SimulatedPicamHardware&) = delete;

  // srf_simulator::SimPlugin: needs the robot's CameraMount; draws the world's SceneSource when it has one
  void initialize(srf_simulator::SimHost& host, srf_simulator::RobotSlot& robot) override;
  void shutdown() override { detach(); }
  // Without a Simulator (tools that step the world themselves). The world is drawn plainly (walls, floor, objects) without a scene
  void attach(srf_simulator::mounts::CameraMount& mount, const srf_simulator::render::SceneSource* scene, const srf_simulator::World* world = nullptr);
  void detach();

  // PicamBaseHardware
  void start() override { connect(); }
  void stop() override { disconnect(); }
  void connect() override;
  void disconnect() override;
  [[nodiscard]] bool is_connected() const override;
  [[nodiscard]] std::optional<PicamImage> wait_image(double timeout) override;
  [[nodiscard]] PicamStats stats() const override;

 private:
  struct Job {
    std::vector<srf_simulator::render::Instance> instances;
    srf_simulator::render::Camera camera;
    srf_simulator::render::RenderOptions options;
    double stamp = 0.0;
  };
  void take(double time);  // simulation thread: copy the scene, queue a job
  void draw();             // worker thread

  const SimulatedPicamOptions options_;
  std::unique_ptr<srf_simulator::render::RobotMesh> robot_mesh_;
  srf_simulator::mounts::CameraMount* mount_ = nullptr;
  const srf_simulator::render::SceneSource* scene_ = nullptr;
  const srf_simulator::World* world_ = nullptr;
  std::uint32_t ticks_ = 0;  // simulation thread: another noise every frame

  std::thread worker_;
  mutable std::mutex mutex_;  // all below
  std::condition_variable changed_;
  bool connected_ = false;
  std::optional<Job> job_;
  std::optional<PicamImage> image_;
  PicamStats stats_;
};

}  // namespace picam_srf::simulator
