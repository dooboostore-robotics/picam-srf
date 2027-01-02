# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project adheres to
[Semantic Versioning](https://semver.org/spec/v2.0.0.html). No version has been released yet.

## [Unreleased]

Not yet tried with a real Raspberry Pi: tested against a stand-in camera and libcamera's virtual camera.

### Changed

- **Breaking**: the camera is read by a `device::Sensor` (`PicamSensor`, `picam_srf/devices/sensor/picam_sensor.hpp`) in the sensor loop, as the other drivers do. `PicamNode` only opens it, still on a thread of its own. An app has to call `context.devices().start()` or no image comes. New parameter `period` (0.01 s).
- **Breaking**: the headers are in the folders that all drivers have: `picam_base_hardware.hpp`, `picam_hardware.hpp` are in `picam_srf/hardware/`. The stand-in of the simulator is in `picam_srf/simulator/hardware/`. Classes are unchanged.
- The texts of the viewer plugins are in `configs/lang/` (were in `artifacts/lang/`). A plugin gives the folder to the viewer (`add_lang` of srf-viz), so they are read at start and not built in.
- Terminal: the tab calls through `ServiceService` (needs the srf-viz with `core/services/`).
- Web: the panel and the tab are classes, one a file, given as `export default` (`SrfViz.PluginDefinition` of srf-viz); the elements are `<picam-srf-panel>` and `<picam-srf-view>`. They look and work as before.
- `PicamNode` is a `LifecycleNode` (srf-engine): active with the first image, inactive while there is no connection, and it can be switched off with `picam/change_state`. It starts by itself as before.
- **Breaking**: one pattern for the names of all drivers: `PicamCamera` → `PicamBaseHardware`, `PicamDevice` → `PicamHardware`, `SimulatedPicam` → `SimulatedPicamHardware`, and their files likewise (`..._hardware`, `..._sensor`); the folder `sim/` is `simulator/` (`picam_srf/simulator/`, target `picam_srf::simulator`, namespace `simulator`); target `picam_srf::device` is `picam_srf::hardware`, CMake option `PICAM_SRF_BUILD_HARDWARE`.
- The web plugin is written in TypeScript with SWC (`viz/web/front/*.ts`) and built into one file, `artifacts/viz/web/picam_srf.js`, served as `/picam_srf.js` (was `/plugins/picam.js`). It looks and works as before, and needs a srf-viz that serves `/swc.js`.
- Qt: the switch of the camera and the JPEG quality do not hold up the window while the robot does not answer.
- The texts of the viewer plugins are in `artifacts/lang/`, one file per language, and shown in the language of the viewer (see "Texts in other languages" of srf-engine).

### Added

- Viewers (web, Qt): a main tab "Picam" with the live picture and graphs of images per second, image age, size of an image and exposure. The right panel keeps status and settings, now with `jpeg_quality` and the topic to read; the picture is no longer in the Qt dock.
- `picam_srf::PicamNode`: publishes the pictures of a Raspberry Pi camera as JPEG (`camera/image_raw/compressed`) and, when enabled, uncompressed (`camera/image_raw`), stamped with the sensor's time, and its health on `diagnostics`. Each topic can be switched at run time (`enable_*` through `<node>/set_parameters`); what is off is not encoded. Opens the camera again when it stops. Publishes no TF, and no `camera_info`: the driver has no calibration of the lens.
- `picam_srf::PicamDevice`: the camera through libcamera, built only when libcamera is found. Picks the sensor mode that sees the whole picture. Several cameras in one program.
- `picam_srf::PicamCamera`: the device interface, for stand-ins.
- `picam_srf::sim::SimulatedPicam` (`sim/`): a camera for srf-simulator with the field of view of Camera Module 1, 2, 3, 3 Wide or HQ.
- Viewer plugins for srf-viz (`viz/`): Qt `picam_srf::viz_qt`, terminal `picam_srf::viz_tui` and web `picam_srf::viz_web` (`plugins/picam.js`) — the state of the camera and a switch per topic; built only where the srf-viz targets exist.
- One-step build: when srf-engine is not next to the repo, CMake fetches it from GitHub (`SRF_ENGINE_GIT_TAG`, default `main`).
- Tests: `picam_srf_tests` (sensor mode, time stamp, JPEG, node on a stand-in camera), `picam_srf_sim_tests`, `picam_srf_viz_tests`.
