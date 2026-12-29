#pragma once

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "picam_srf/picam_base_hardware.hpp"
#include "srf_engine/lifecycle/lifecycle_node.hpp"

namespace picam_srf {

// The one thing to create: a Raspberry Pi camera as a sensor of the robot. Opens the camera on its own thread (and again when
// it stops), publishes its images — <camera_name>/image_raw/compressed (Image "jpeg"), <camera_name>/image_raw (Image "rgb8") —
// stamped with the time the sensor took them, and its health on `diagnostics` (connected, camera, camera_fps, compressed_rate,
// raw_rate, dropped_frames, late_frames, exposure_ms, analogue_gain, image_age).
// Hand it the real PicamHardware (owned) or any PicamBaseHardware, e.g. a stand-in (borrowed). Size, fps and exposure belong to the
// device: PicamHardware::Options.
//
// States (LifecycleNode, srf-engine docs/lifecycle.md): configure opens the camera, active publishes, cleanup closes it. It starts by itself.
// Active with the first data of a connection, inactive while there is no connection — unless a person deactivated it: then it stays off.
//
// Parameters:
//   enable_compressed true, enable_raw false — switch at run time through <node>/set_parameters. What is off is not encoded
//   either; the camera keeps running, so that it is back at once
// Read-only:
//   camera_name "camera" (the prefix of the defaults below), compressed_topic "<camera_name>/image_raw/compressed",
//   raw_topic "<camera_name>/image_raw", frame_id "<camera_name>_optical_frame"
// Changeable:
//   jpeg_quality 70, diagnostics_period 1.0 s, data_timeout 1.0 s, diagnostics_name "Picam"
class PicamNode final : public srf_engine::LifecycleNode {
 public:
  PicamNode(srf_engine::Context& context, std::unique_ptr<PicamBaseHardware> camera, std::string name = "picam",
            std::map<std::string, srf_engine::ParamValue> parameters = {});
  PicamNode(srf_engine::Context& context, PicamBaseHardware& camera, std::string name = "picam",
            std::map<std::string, srf_engine::ParamValue> parameters = {});
  ~PicamNode() override;

 private:
  CallbackReturn on_configure(const State& previous) override;
  CallbackReturn on_activate(const State& previous) override;
  CallbackReturn on_cleanup(const State& previous) override;
  [[nodiscard]] std::string trouble() const;
  static constexpr std::size_t kKinds = 2;  // compressed, raw

  void run();  // the camera's thread
  void publish_image(PicamImage image);
  void publish_diagnostics();

  std::unique_ptr<PicamBaseHardware> owned_;
  PicamBaseHardware& camera_;
  std::array<srf_engine::Parameter<bool>, kKinds> enabled_;
  std::array<std::string, kKinds> topics_;
  std::string frame_id_;
  srf_engine::Parameter<std::int64_t> jpeg_quality_;
  srf_engine::Parameter<double> data_timeout_;
  srf_engine::Parameter<std::string> diagnostics_name_;

  struct Counts {
    std::array<std::uint64_t, kKinds> messages{};
    std::uint64_t late = 0;
    double image_stamp = -1.0;  // of the last image published, < 0 = none yet
    double camera_at = -1.0;    // when the camera last delivered (or was opened), < 0 = not opened yet
  };
  std::mutex mutex_;
  std::condition_variable closed_;
  std::atomic<bool> there_{false};  // images come
  bool closing_ = false;       // (mutex_)
  Counts counts_;              // (mutex_)
  Counts reported_;            // (timer)
  std::uint64_t reported_frames_ = 0;
  double reported_at_ = 0.0;
  std::string said_;  // the last status that was logged
  srf_engine::Timer diagnostics_timer_;
  std::thread thread_;
};

}  // namespace picam_srf
