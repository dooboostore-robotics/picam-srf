English · [한국어](README_KO.md)

# picam-srf

**Plug in the camera. Get pictures.** The driver for Raspberry Pi camera modules. JPEG small enough for Wi-Fi, stamped with the moment the sensor took it. [See it on the site](https://dooboostore-robotics.github.io/package/picam-srf).

![Picture of a room from a camera near the floor](docs/images/front/hero.jpg)

*What a simulated camera on the front of a robot sees. Simulation; not tried on a real Raspberry Pi yet.*

| No ROS 2, no OpenCV | Only what is watched | It says what is wrong |
|---|---|---|
| It reads the camera through libcamera and creates one node: `PicamNode`. | JPEG and raw pictures are separate topics. Switch them on and off while it runs. | A silent camera is opened again, and `diagnostics` tells why. |

## Try it: without a camera

The tests put a stand-in in the place of the camera and run the real node on it:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j 4
SRF_TEST_FILTER=picam_node ./build/picam_srf_tests
```

```text
running 14 tests
[ OK ] picam_node_publishes_jpeg_and_nothing_else_by_default
[ OK ] picam_node_stamps_with_the_time_of_the_sensor
[ OK ] picam_node_switches_topics_while_it_runs
[ OK ] picam_node_drops_late_images
[ OK ] picam_node_says_what_is_wrong_and_tries_again
[ OK ] picam_node_opens_a_silent_camera_again
[ OK ] picam_node_camera_name_prefixes_topics_and_frame
[ OK ] picam_node_ends_quickly
all tests passed (9 ran)
```

[Getting started](#getting-started) lists what to install first. For the camera itself see [On the Raspberry Pi](#on-the-raspberry-pi).

## What is inside

Raspberry Pi camera driver for [srf](https://github.com/dooboostore-robotics/srf), the ROS 2–style C++ robotics framework: connect a camera module to the camera port (CSI) and its pictures arrive as srf topics — JPEG, small enough for Wi-Fi, stamped with the moment the sensor took them. It reads the camera through [libcamera](https://libcamera.org); you need neither ROS 2 nor OpenCV.

**Not yet tried with a real Raspberry Pi.** See [What was checked](#what-was-checked).

## Supported cameras

| Camera | Sensor | Whole-picture mode the driver picks | Field of view (h × v) | In Ubuntu 26.04's libcamera 0.7.0 |
|---|---|---|---|---|
| Camera Module 1 | OV5647 | 1296×972 | 53.5° × 41.4° | yes |
| Camera Module 2 | IMX219 | 1640×1232 (up to 41 fps) | 62.2° × 48.8° | yes |
| Camera Module 2 made from November 2026 on | IMX355 | — | as above | **no** (no tuning file). Raspberry Pi OS, fully updated |
| Camera Module 3 | IMX708 | 2304×1296 (up to 56 fps) | 66° × 41° | yes |
| Camera Module 3 Wide | IMX708 | 2304×1296 (up to 56 fps) | 102° × 67° | yes |
| HQ Camera | IMX477 | 2028×1520 (up to 40 fps) | depends on the lens | yes |
| Global Shutter Camera | IMX296 | 1456×1088 (up to 60 fps) | depends on the lens | yes |

(Modes and angles from Raspberry Pi's [hardware specifications](https://www.raspberrypi.com/documentation/accessories/camera.html#hardware-specification) and the Linux drivers; the last column from the files in Ubuntu's `libcamera-ipa` package. None of them was tried with this driver yet.)

Left alone, libcamera takes the sensor mode nearest to the image size, and on some modules that one is cut out of the middle: Camera Module 2 at 640×480 becomes a 2.5× zoom. The driver therefore asks for the smallest mode that sees the whole picture.

An image of another shape than the sensor's loses its sides, nothing is squeezed: Camera Module 3 is 16:9, so 640×480 sees 52° instead of 66°. Use 768×432 there.

USB cameras are not supported.

| Layer | Class | What it does |
|---|---|---|
| **Node** | `picam_srf::PicamNode` | **The one thing to create.** Opens the camera on its own thread (and again when it stops) and publishes its health. Configured through srf parameters. |
| Sensor | `picam_srf::PicamSensor` | Made by the node: a `device::Sensor` in `context.devices()`. Takes the newest picture, encodes and publishes it, and never waits. |
| Device | `picam_srf::PicamHardware` | The camera through libcamera. The Raspberry Pi's image processor scales and converts to RGB; nothing is copied unless the node asks for a frame. |
| Device interface | `picam_srf::PicamBaseHardware` | What the node talks to. Implement it to plug in a stand-in. |
| Simulator | `picam_srf::simulator::SimulatedPicamHardware` | A stand-in fed by srf-simulator, with the field of view of each module. See [Simulator](#simulator). |
| Helpers | `frame_encode.hpp`, `capture_math.hpp` | JPEG encoding (libjpeg); choice of the sensor mode and the time stamp. Pure functions, unit-tested. |

The interface, node and helpers build without libcamera, so they build and test on any computer; only `PicamHardware` needs it.

## Flow

```mermaid
flowchart LR
    C["camera module<br/>CSI"] --> L["libcamera<br/>size, RGB"]
    L --> D["PicamHardware<br/>newest frame"]
    D --> N["PicamSensor<br/>JPEG"]
    S["simulator"] -.-> N
    N -->|image_raw/compressed<br/>image_raw| V["viewer<br/>detector"]
    N -->|diagnostics| H["status panel"]
```

Parts, threads, the way of a frame and what happens when the pictures stop: [architecture](docs/architecture.md). What was checked and what is not measured yet: [What was checked](#what-was-checked), [Measured](#measured).

## On the Raspberry Pi

1. Switch it off, put the ribbon cable into the port labelled **CSI** or **CAM** (not DSI), contacts the right way round, and start it again.
2. Install libcamera and the test program:
   - **Raspberry Pi OS**: `sudo apt install libcamera-dev rpicam-apps` (Raspberry Pi's own libcamera, the best supported).
   - **Ubuntu 26.04**: `sudo apt install libcamera-dev libcamera-ipa rpicam-apps`.
   - **Ubuntu 24.04**: the same two libcamera packages, but not `rpicam-apps` (`cam -l` of `libcamera-tools` lists the cameras). Its libcamera 0.2.0 does not support the Raspberry Pi 5: build [Raspberry Pi's libcamera](https://github.com/raspberrypi/libcamera) there.
3. The user that runs the robot must be in the group `video`: `sudo usermod -aG video $USER`, then log in again.
4. `rpicam-hello --list-cameras` (or `cam -l`) must list the camera. If it does not, this driver cannot find it either.
5. Stop every other program that uses the camera: only one can.

## Topics

| Topic (default) | Type | Published |
|---|---|---|
| `camera/image_raw/compressed` | `Image`, encoding `jpeg` | `enable_compressed` (**on** by default) |
| `camera/image_raw` | `Image`, encoding `rgb8` | `enable_raw` (off by default: 640×480 at 15 fps is 14 MB/s, too much for Wi-Fi) |
| `camera/camera_info` | — | not published: the driver has no calibration of the lens |
| `diagnostics` | `DiagnosticArray` | once a second |

Both images carry the frame `camera_optical_frame` and the time the sensor took them. `rgb8` rows can end in padding: use `step`.

**Names.** Topics and settings are those of [camera_ros](https://github.com/christianrauch/camera_ros), the ROS 2 node that TurtleBot3 uses for this camera: its node is called `camera`, so it publishes `camera/image_raw` and `camera/image_raw/compressed`. Here the prefix is a parameter, `camera_name`, as in realsense-srf, because srf nodes are named after the device. A RealSense publishes under `camera/color/…` and `camera/depth/…`, so both can run on one robot.

### Two cameras

A Raspberry Pi 5 has two camera ports. Create a device and a node for each:

```cpp
#include "picam_srf/nodes/picam_node.hpp"
#include "picam_srf/hardware/picam_hardware.hpp"

picam_srf::PicamHardware::Options left, right;
right.camera = "1";
picam_srf::PicamNode left_camera(context, std::make_unique<picam_srf::PicamHardware>(left), "picam_left",
                                 {{"camera_name", std::string("left")}, {"diagnostics_name", std::string("Picam left")}});
picam_srf::PicamNode right_camera(context, std::make_unique<picam_srf::PicamHardware>(right), "picam_right",
                                  {{"camera_name", std::string("right")}, {"diagnostics_name", std::string("Picam right")}});
context.devices().start();  // once, after the last node: now the pictures are read
```

The two are not synchronised. The order of the numbers is libcamera's; `camera` also takes the id that `rpicam-hello --list-cameras` shows, which stays the same.

## Getting started

Copy the blocks in order — no camera needed. Steps 3 to 6 were run on Ubuntu 24.04 (GCC 13, CMake 3.28); macOS has not been tried yet.

### 1. Prerequisites

CMake 3.25 or newer, a C++20 compiler, git, zlib, zstd and libsodium (for srf-engine) and libjpeg. libcamera (0.2 or newer) is optional: only the real camera (`picam_srf::hardware`) needs it.

- **Ubuntu / Raspberry Pi OS** — the packages `build-essential`, `cmake`, `git`, `zlib1g-dev`, `libzstd-dev`, `libsodium-dev`, `libjpeg-dev`, and on the Raspberry Pi `pkg-config` and `libcamera-dev`.
- **macOS** — the Xcode Command Line Tools, CMake, `zstd`, `libsodium` and `jpeg-turbo`. Without the real camera.

### 2. Get the source

```bash
git clone https://github.com/dooboostore-robotics/picam-srf.git && cd picam-srf
```

### 3. Configure

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

The driver needs [srf-engine](https://github.com/dooboostore-robotics/srf-engine). If a checkout sits next to this repo (`../srf-engine`, or `-DSRF_ENGINE_DIR=/path`) it is used; otherwise the first configure downloads it from GitHub (`-DSRF_ENGINE_GIT_TAG=main`), so it needs network access. It prints `picam_srf: device enabled (libcamera …)` or `libcamera not found — device disabled (interface and node still build)`.

### 4. Build

```bash
cmake --build build -j 4
```

### 5. Test

```bash
ctest --test-dir build --output-on-failure
```

You should see `100% tests passed, 0 tests failed out of 1` (`picam_srf_tests`: sensor mode, time stamp, JPEG, node).

### 6. Try it

```bash
SRF_TEST_FILTER=picam_node ./build/picam_srf_tests
```

This runs `PicamNode` on a stand-in for the camera ([tests/fake_picam.hpp](tests/fake_picam.hpp)) and checks that it publishes JPEG with the sensor's time, switches topics while it runs, drops late images, says what is wrong and opens a silent camera again. You should see nine `[ OK ] picam_node_…` lines and `all tests passed (9 ran)`. With a camera, follow [On the Raspberry Pi](#on-the-raspberry-pi) and create the node as shown in [Use it in your srf project](#use-it-in-your-srf-project).

### 7. Use it in your project

With CMake's FetchContent — nothing to clone by hand (srf-engine comes along unless your project already has `srf_engine::srf_engine`):

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_robot LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)

include(FetchContent)
FetchContent_Declare(picam_srf GIT_REPOSITORY https://github.com/dooboostore-robotics/picam-srf.git GIT_TAG main GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(picam_srf)

add_executable(my_robot main.cpp)
target_link_libraries(my_robot PRIVATE picam_srf::picam_srf)
if(TARGET picam_srf::hardware)              # libcamera was found
  target_link_libraries(my_robot PRIVATE picam_srf::hardware)
  target_compile_definitions(my_robot PRIVATE MY_ROBOT_HAS_PICAM=1)
endif()
```

Or add it as a git submodule next to srf-engine and use `add_subdirectory`, engine first (what [srf-examples](https://github.com/dooboostore-robotics/srf-examples) does).

`GIT_TAG main` follows the latest commit; pin a commit hash for reproducible builds. The code to create the node is in the next section.

### 8. Troubleshooting

The node says what is wrong in the log and on `diagnostics` (and so in the viewer panel):

| Message | What to do |
|---|---|
| `no camera found - …` | Follow [On the Raspberry Pi](#on-the-raspberry-pi) from step 1. The node looks again every 3 s, but the Raspberry Pi itself finds a camera only while it starts up: after putting the cable in, restart it. |
| `camera '1' not found - there is …` | Set `camera` to one of the listed numbers or ids. |
| `the camera is in use by another program - …` | Stop the other one (`rpicam-…`, a ROS camera node, a second robot program). |
| `… is not a Raspberry Pi camera module on the camera port` | libcamera found another camera, for example a USB one. Choose the right one with `camera`. |
| `… cannot deliver RGB images of …` | Choose another `width` and `height`. |
| `no memory for the images - …` | Choose a smaller size. |
| `the camera sends no images - …` | The cable is loose or damaged. The node opens the camera again every 3 s. |
| `images older than 0.5 s are dropped (late_frames) - …` | The computer cannot keep up: choose a smaller size or `fps`. |
| `connected, everything is off` | Not a fault: both topics are switched off in the node. |

A growing `dropped_frames` with status `ok` means the camera itself skipped images, usually because the computer was busy.

Building:

- **`Could NOT find JPEG`** — install `libjpeg-dev`.
- **`libcamera not found — device disabled`** — expected on a computer without it. On the Raspberry Pi install `libcamera-dev` and `pkg-config`; for a libcamera in another place set `PKG_CONFIG_PATH`.
- **`CMake 3.25 or higher is required`** — your CMake is too old. Install a newer one from [Kitware's APT repository](https://apt.kitware.com/).
- **The first configure hangs or fails at `srf_engine`** — it is cloning srf-engine from GitHub. Check the network, or clone it yourself next to this repo and configure again.

## Use it in your srf project

Add the library to your build as in [Getting started › 7](#7-use-it-in-your-project), then create the node:

```cpp
#include "picam_srf/nodes/picam_node.hpp"
#include "picam_srf/hardware/picam_hardware.hpp"

picam_srf::PicamHardware::Options options;  // device defaults below
picam_srf::PicamNode camera(context, std::make_unique<picam_srf::PicamHardware>(options));
context.devices().start();  // once, after the last node (srf_engine/device/device_manager.hpp). stop() before the nodes go
```

| Node parameter | Default | Meaning |
|---|---|---|
| `enable_compressed` | `true` | Publish the JPEG images. Changeable at run time |
| `enable_raw` | `false` | Publish the uncompressed images. Changeable at run time |
| `jpeg_quality` | `70` | 1 to 100. Changeable at run time |
| `period` | `0.01` s | How often the sensor loop looks for a new picture. Changeable at run time |
| `camera_name` | `camera` | Prefix of the three names below (read-only) |
| `compressed_topic` / `raw_topic` | `<camera_name>/image_raw/compressed` / `<camera_name>/image_raw` | Topic names; given explicitly they win (read-only) |
| `frame_id` | `<camera_name>_optical_frame` | Frame of the lens: z forward, x right, y down (read-only) |
| `diagnostics_period` / `data_timeout` | `1.0` / `1.0` s | Health report interval; without a frame for this long the status is a warning. Changeable at run time |
| `diagnostics_name` | `Picam` | Name in the `diagnostics` status. Changeable at run time |

| `PicamHardware::Options` | Default | Meaning |
|---|---|---|
| `camera` | `"0"` | Number in libcamera's list, or its id |
| `width`, `height` | `640`, `480` | Image size |
| `fps` | `15` | Fixed frame rate |
| `exposure_time` | `0` | µs; 0 = automatic exposure and gain |
| `analogue_gain` | `1.0` | With `exposure_time` only |

The node publishes its health on `diagnostics` once a second: connected, camera (sensor, size, sensor mode), camera_fps, compressed_rate · raw_rate (Hz, or `off`), dropped_frames, late_frames, exposure_ms, analogue_gain, image_age (s).

`PicamNode` has states ([lifecycle](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/lifecycle.md)): `active` with the first image, `inactive` while there is no connection, and `active` again when the data is back. `picam/change_state` with `deactivate` stops all its topics and keeps the camera open, `cleanup` closes the camera; a node a person deactivated stays off until a person activates it. No app needs to do anything.

The node publishes **no TF**: the robot's URDF says where `camera_optical_frame` is.

| CMake option | Default | Meaning |
|---|---|---|
| `PICAM_SRF_BUILD_HARDWARE` | `ON` | Build `picam_srf::hardware` when libcamera (0.2 or newer) is found through pkg-config |
| `PICAM_SRF_BUILD_TESTS` | `ON` when top-level | Build the unit tests |

### Why 640×480 at 15 fps

- 640×480 is what TurtleBot3 starts this camera with, and 15 fps and JPEG quality 70 are realsense-srf's defaults: two cameras on a robot behave alike.
- The image processor does the scaling and the color conversion. What is left for the processor is JPEG encoding, with libjpeg on one core. **Estimate, not a measurement:** a Raspberry Pi 4 should need a few percent of its four cores for 15 of these images a second (one takes about 1 ms on a PC, and a core of the Raspberry Pi 4 is taken to be 5 to 10 times slower). See `top` on yours before you go up.
- No hardware encoder is used. The Raspberry Pi 4 has them; the Raspberry Pi 5 [encodes video in software](https://www.raspberrypi.com/documentation/computers/camera_software.html#rpicam-vid), so this way works the same on both.

### Switching topics on and off

Each topic can be switched while the node runs, through its standard parameter service `<node>/set_parameters`. What is off is not encoded, and with both off no frame is even copied. The camera keeps running, so that it is back at once with its exposure settled, and nothing is reported as a fault. As in the other srf drivers, a topic that is on is encoded whether or not somebody listens.

- In a viewer: the buttons of the Picam panel (web, Qt) or `1`, `2` and Enter on the Picam screen (terminal) — see [Viewer plugins](#viewer-plugins).
- From code, on the same machine or another one:

```cpp
#include "srf_engine/msgs.hpp"
#include "srf_engine/parameter_rpc.hpp"

using namespace srf_engine::msgs::rcl_interfaces;
SetParametersRequest request;
request.parameters.push_back({"enable_raw", srf_engine::parameter_value_message(true)});
context.services().call<SetParametersRequest, SetParametersResponse>("picam/set_parameters", request);
```

### Time stamps

libcamera stamps every frame with the time since start-up at which it began. The node moves that moment to system time, by reading both clocks together for each frame — so the stamp is right even after the clock was set over the network. It is the start of the frame: at the first row, not the middle of the picture. An image older than 0.5 s is dropped.

### With SLAM

- **Rolling shutter.** All modules but the Global Shutter Camera read the picture row by row, up to 24 ms from top to bottom on Camera Module 2 (1 / 41 fps). While the robot turns, vertical edges lean: at 1 rad/s by up to 1.4°, 14 pixels of 640. Turn slowly, or use the Global Shutter Camera.
- **Automatic exposure** may expose for a whole frame, 67 ms at 15 fps, which smears the picture indoors while moving, and it changes the brightness between images. Set `fps` to 30 to halve that, or fix `exposure_time`.
- The driver does not move the lens of Camera Module 3: it stays where libcamera puts it, since focusing would change the camera's geometry.
- Without `CameraInfo` a consumer has to know the lens itself, for example from the fields of view above.

## Viewer plugins

![Picam tab of the web viewer: the simulated camera picture, graphs of images per second, image age and size, and the status panel](docs/images/picam-view.jpg)

*The web plugin with the simulated camera, in the multi-control-ws simulator (640×480 at 30 fps).*

Optional plugins for the [srf-viz](https://github.com/dooboostore-robotics/srf-viz) viewers. They use only topics and the parameter service, never the device, so they work from a viewer on another machine. "no data" when nothing arrived for 3 s.

- **Main tab** (web, Qt) — the live picture, received only while the tab is to be seen: the JPEG topic, or the raw one when only that is on. Beside it graphs of the last 10, 30 or 60 s (with a pause button): images per second taken, sent and received, image age, size of an image, and exposure when the camera tells it. When there is no picture, the tab says why and what to do.
- **Right panel** (web, Qt) — status: level and message, camera and fps, images per second of each topic, dropped images, exposure, image age. Then the settings: the topic to read (a list of those the robot has, or type one; kept for the next time), `jpeg_quality`, and an on/off switch for each topic (the node's `enable_*` parameters).
- **Terminal** — one screen with the same status and switches, no picture and no graphs.

| Viewer | Library (`viz/`) | Register in the viewer's main | Plugin id |
|---|---|---|---|
| Qt | `picam_srf::viz_qt` (`viz/qt/picam_srf_qt_plugin.hpp`) | `picam_srf::viz::register_qt_plugin(registry);` | `picam` (tab and dock "Picam") |
| Terminal | `picam_srf::viz_tui` (`viz/tui/picam_plugin.hpp`) | `registry.add("picam", [] { return std::make_unique<picam_srf::viz::PicamTuiPlugin>(); });` | `picam` (main menu → "Picam" screen) |
| Web | `picam_srf::viz_web` (`viz/web/picam_srf_web_plugin.hpp`) | `picam_srf::viz::register_web_plugin(registry);` | `picam` (tab and panel "Picam") |

Each `register_*_plugin` and `PicamTuiPlugin` take two optional names: the node's `diagnostics_name` (default `"Picam"`) and the node's own name (default `"picam"`), which the switches use.

The Qt and web ones also take the JPEG topic to start with (default `"camera/image_raw/compressed"`; the raw one is the same without `/compressed`); what the user picks in the panel wins. The **RealSense Camera** tab of [realsense-srf](https://github.com/dooboostore-robotics/realsense-srf)'s web plugin can show the same picture: give it `.color_topic = "camera/image_raw/compressed"`.

Each library is built only where its srf-viz target exists (`srf_viz::qt`, `srf_viz::tui`, `srf_viz::web`). An app viewer adds `viz/` itself — adding it more than once is safe:

```cmake
add_subdirectory(<path>/picam-srf/viz ${CMAKE_CURRENT_BINARY_DIR}/picam_srf_viz)
target_link_libraries(my_viz_web PRIVATE picam_srf::viz_web)   # or picam_srf::viz_qt · picam_srf::viz_tui
```

This repo's own `CMakeLists.txt` also ends with `add_subdirectory(viz)`, which builds the plugins when srf-viz was added before the driver.

## Simulator

`simulator/` has a camera for [srf-simulator](https://github.com/dooboostore-robotics/srf-simulator): `picam_srf::simulator::SimulatedPicamHardware` implements `PicamBaseHardware`, so the same `PicamNode` runs on it, on simulated time.

```cmake
add_subdirectory(<path>/picam-srf/simulator ${CMAKE_CURRENT_BINARY_DIR}/picam_srf_simulator)  # after srf-simulator
target_link_libraries(my_simulator PRIVATE picam_srf::simulator)
```

```cpp
#include "picam_srf/nodes/picam_node.hpp"
#include "picam_srf/simulator/hardware/simulated_picam_hardware.hpp"

picam_srf::simulator::SimulatedPicamOptions options;
options.module = picam_srf::simulator::Module::v2();
options.urdf_path = "robot.urdf";  // must have the link camera_optical_frame, or set options.link
picam_srf::simulator::SimulatedPicamHardware sim_camera(options);  // attach it with simulator.add_plugin(...), or attach() to a CameraMount
picam_srf::PicamNode camera(context, sim_camera);
context.devices().start();
```

| Module | Horizontal field of view of the whole sensor | Source |
|---|---|---|
| `Module::v1()` | 53.50° | Raspberry Pi's hardware specifications before Module 1 was retired ([revision](https://github.com/raspberrypi/documentation/blob/30e5e9f237dda1363499f56073c54468524dfdf7/documentation/asciidoc/accessories/camera/camera_hardware.adoc)) |
| `Module::v2()` | 62.2° | [hardware specifications](https://www.raspberrypi.com/documentation/accessories/camera.html#hardware-specification) |
| `Module::v3()` | 66° | the same |
| `Module::v3_wide()` | 102° | the same |
| `Module::hq(focal_length_mm)` | 2 · atan(width / 2 / focal length), 55° with 6 mm | sensor width 6.287 mm from the same |

Published angles, not calibrations of real units. The vertical angle follows from the shape of the sensor, within 1° of the published one (Module 3 Wide: 3°, because its lens is not a pinhole). The frame rate is the tick of the robot's `CameraMount`.

| Effect | Simulated |
|---|---|
| Field of view, sides lost to the image shape | yes |
| Pixel noise, darker corners | yes, the renderer's, with the strength the simulated RealSense uses. Not measured on a Raspberry Pi camera |
| Motion blur, automatic exposure | no. realsense-srf's simulated camera has both, but inside its own class; they belong in srf-simulator, for both cameras |
| Rolling shutter | no. There are only upper limits for the time from the first row to the last (24 ms on Module 2, 18 ms on Module 3: one frame at the mode's highest rate), no measured values, and nothing in srf uses this camera for SLAM yet. A real robot will do worse than the simulated one while it turns |
| Lens distortion | no. Matters most for Module 3 Wide |

## What was checked

| | |
|---|---|
| Runs, with a stand-in camera | the node, the viewer plugins, the simulated camera |
| Runs, with libcamera 0.7.0's *virtual* camera on a PC | opening, streaming, stopping, reconnecting, two cameras in one program and the time stamps of `PicamHardware`, with its pixel format changed (the virtual camera has no RGB) |
| Compiled only | `PicamHardware` as it is, against libcamera 0.2.0 (Ubuntu 24.04) and 0.7.0 (Ubuntu 26.04), x86-64 |
| From documents only | everything about a real Raspberry Pi: sensor modes, colors (red and blue not swapped), exposure, processor load, two cameras at once |

## Measured

Not measured yet: processor load, latency and the frame rate reached, on any Raspberry Pi.

## Layout

```
include/picam_srf/  hardware/picam_base_hardware.hpp  hardware/picam_hardware.hpp  devices/sensor/picam_sensor.hpp  frame_encode.hpp  capture_math.hpp  nodes/picam_node.hpp
src/                the same
tests/              test_capture_math.cpp  test_frame_encode.cpp  test_picam_node.cpp  fake_picam.hpp  test_images.hpp
simulator/                simulated camera for srf-simulator — see "Simulator"
docs/               architecture.md
viz/                viewer plugins: core/ qt/ tui/ web/ tests/ — see "Viewer plugins"
```

## License

MIT — see [LICENSE](LICENSE).
