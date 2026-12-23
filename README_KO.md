[English](README.md) · 한국어

# picam-srf

ROS 2 스타일의 C++ 로보틱스 프레임워크 [srf](https://github.com/dooboostore-robotics/srf) 용 라즈베리파이 카메라 드라이버입니다. 카메라 모듈을 카메라 포트 (CSI) 에 꽂으면 영상이 srf topic 으로 들어옵니다 — Wi-Fi 로 보낼 만큼 작은 JPEG 이고, 센서가 찍은 시각이 붙습니다. 카메라는 [libcamera](https://libcamera.org) 로 읽습니다. ROS 2 도 OpenCV 도 필요 없습니다.

**진짜 라즈베리파이로는 아직 확인하지 않았습니다.** [확인한 것](#확인한-것)을 보세요.

## 지원 카메라

| 카메라 | 센서 | 드라이버가 고르는 전체 화면 모드 | 화각 (가로 × 세로) | Ubuntu 26.04 의 libcamera 0.7.0 |
|---|---|---|---|---|
| Camera Module 1 | OV5647 | 1296×972 | 53.5° × 41.4° | 됨 |
| Camera Module 2 | IMX219 | 1640×1232 (41 fps 까지) | 62.2° × 48.8° | 됨 |
| 2026년 11월부터 만든 Camera Module 2 | IMX355 | — | 위와 같음 | **안 됨** (튜닝 파일이 없음). 최신으로 올린 Raspberry Pi OS 를 쓰세요 |
| Camera Module 3 | IMX708 | 2304×1296 (56 fps 까지) | 66° × 41° | 됨 |
| Camera Module 3 Wide | IMX708 | 2304×1296 (56 fps 까지) | 102° × 67° | 됨 |
| HQ Camera | IMX477 | 2028×1520 (40 fps 까지) | 렌즈에 따라 | 됨 |
| Global Shutter Camera | IMX296 | 1456×1088 (60 fps 까지) | 렌즈에 따라 | 됨 |

(모드와 각도는 라즈베리파이의 [하드웨어 사양](https://www.raspberrypi.com/documentation/accessories/camera.html#hardware-specification)과 리눅스 드라이버에서, 마지막 칸은 Ubuntu `libcamera-ipa` 패키지에 든 파일에서 옮겼습니다. 이 드라이버로 꽂아 본 것은 아직 없습니다.)

그냥 두면 libcamera 는 영상 크기에 가장 가까운 센서 모드를 고르는데, 모듈에 따라 그 모드는 가운데만 잘라 낸 것입니다: Camera Module 2 를 640×480 으로 쓰면 2.5배 확대가 됩니다. 그래서 드라이버는 전체 화면을 보는 가장 작은 모드를 달라고 합니다.

영상의 가로세로 비가 센서와 다르면 찌그러뜨리지 않고 옆을 잘라 냅니다: Camera Module 3 은 16:9 라 640×480 이면 66° 가 아니라 52° 를 봅니다. 768×432 를 쓰세요.

USB 카메라는 지원하지 않습니다.

| 계층 | 클래스 | 하는 일 |
|---|---|---|
| **Node** | `picam_srf::PicamNode` | **직접 만드는 건 이것 하나뿐입니다.** 카메라를 자기 스레드에서 열고 (멈추면 다시 열고), 영상을 인코딩해 자기 상태와 함께 publish 합니다. srf parameter 로 설정합니다. |
| 장치 | `picam_srf::PicamDevice` | libcamera 로 여는 진짜 카메라. 크기 조절과 RGB 변환은 라즈베리파이의 영상 처리기가 하고, node 가 달라고 할 때만 복사합니다. |
| 장치 인터페이스 | `picam_srf::PicamCamera` | node 가 상대하는 것. 구현하면 대역을 꽂을 수 있습니다. |
| 시뮬레이터 | `picam_srf::sim::SimulatedPicam` | srf-simulator 로 그리는 대역. 모듈마다 화각이 다릅니다. [시뮬레이터](#시뮬레이터) 참고. |
| 도우미 | `frame_encode.hpp`, `capture_math.hpp` | JPEG 인코딩 (libjpeg), 센서 모드 고르기와 시각 계산. 순수 함수이고 단위 테스트가 있습니다. |

인터페이스 · node · 도우미는 libcamera 없이 빌드되므로 어느 컴퓨터에서나 빌드하고 시험할 수 있습니다. `PicamDevice` 만 libcamera 가 필요합니다.

## 라즈베리파이에서 할 일

1. 전원을 끄고, 리본 케이블을 **CSI** 나 **CAM** 이라고 적힌 포트에 (DSI 아님) 접점 방향을 맞춰 꽂고, 다시 켭니다.
2. libcamera 와 확인용 프로그램을 설치합니다:
   - **Raspberry Pi OS**: `sudo apt install libcamera-dev rpicam-apps` (라즈베리파이가 고친 libcamera, 지원이 가장 넓습니다).
   - **Ubuntu 26.04**: `sudo apt install libcamera-dev libcamera-ipa rpicam-apps`.
   - **Ubuntu 24.04**: libcamera 패키지 둘은 같지만 `rpicam-apps` 가 없습니다 (`libcamera-tools` 의 `cam -l` 이 카메라를 보여 줍니다). libcamera 가 0.2.0 이라 라즈베리파이 5 는 안 되니, 거기서는 [라즈베리파이의 libcamera](https://github.com/raspberrypi/libcamera) 를 빌드하세요.
3. 로봇을 돌리는 사용자가 `video` 그룹에 있어야 합니다: `sudo usermod -aG video $USER` 하고 다시 로그인합니다.
4. `rpicam-hello --list-cameras` (또는 `cam -l`) 에 카메라가 나와야 합니다. 거기 없으면 이 드라이버도 못 찾습니다.
5. 카메라를 쓰는 다른 프로그램을 모두 끕니다. 한 번에 하나만 쓸 수 있습니다.

## Topic

| Topic (기본값) | 타입 | 내는 때 |
|---|---|---|
| `camera/image_raw/compressed` | `Image`, encoding `jpeg` | `enable_compressed` (**기본으로 켜짐**) |
| `camera/image_raw` | `Image`, encoding `rgb8` | `enable_raw` (기본으로 꺼짐: 640×480, 15 fps 면 14 MB/s 라 Wi-Fi 에는 너무 큽니다) |
| `camera/camera_info` | — | 지원 안 함: srf-engine 에 아직 `CameraInfo` 메시지가 없습니다 |
| `diagnostics` | `DiagnosticArray` | 1초마다 |

두 영상 모두 frame 은 `camera_optical_frame`, 시각은 센서가 찍은 때입니다. `rgb8` 은 줄 끝에 빈 바이트가 있을 수 있으니 `step` 을 쓰세요.

**이름.** topic 과 설정 이름은 TurtleBot3 가 이 카메라에 쓰는 ROS 2 node 인 [camera_ros](https://github.com/christianrauch/camera_ros) 를 따릅니다: 그 node 의 이름이 `camera` 라 `camera/image_raw` 와 `camera/image_raw/compressed` 로 냅니다. srf 의 node 는 장치 이름으로 부르므로, 여기서는 realsense-srf 처럼 앞머리를 parameter `camera_name` 으로 둡니다. RealSense 는 `camera/color/…` 와 `camera/depth/…` 로 내므로 한 로봇에서 둘을 같이 돌릴 수 있습니다.

### 카메라 두 대

라즈베리파이 5 에는 카메라 포트가 둘 있습니다. 장치와 node 를 하나씩 만드세요:

```cpp
picam_srf::PicamDevice::Options left, right;
right.camera = "1";
picam_srf::PicamNode left_camera(context, std::make_unique<picam_srf::PicamDevice>(left), "picam_left",
                                 {{"camera_name", std::string("left")}, {"diagnostics_name", std::string("Picam left")}});
picam_srf::PicamNode right_camera(context, std::make_unique<picam_srf::PicamDevice>(right), "picam_right",
                                  {{"camera_name", std::string("right")}, {"diagnostics_name", std::string("Picam right")}});
```

둘이 찍는 때는 맞추지 않습니다. 번호 차례는 libcamera 가 정합니다. `camera` 에 `rpicam-hello --list-cameras` 가 보여 주는 id 를 적으면 늘 같은 카메라입니다.

## 시작하기

블록을 순서대로 복사해 실행하세요 — 카메라는 없어도 됩니다. 3 ~ 6 단계는 Ubuntu 24.04 (GCC 13, CMake 3.28) 에서 실행해 확인했습니다. macOS 는 아직 해 보지 않았습니다.

### 1. 준비물

CMake 3.25 이상, C++20 컴파일러, git, zlib · zstd (srf-engine 용), libjpeg. libcamera (0.2 이상) 는 선택입니다: 진짜 카메라 (`picam_srf::device`) 만 필요로 합니다.

- **Ubuntu / Raspberry Pi OS** — 패키지 `build-essential`, `cmake`, `git`, `zlib1g-dev`, `libzstd-dev`, `libjpeg-dev`, 라즈베리파이에서는 `pkg-config` 와 `libcamera-dev` 도.
- **macOS** — Xcode Command Line Tools, CMake, `zstd`, `jpeg-turbo`. 진짜 카메라는 빠집니다.

### 2. 소스 받기

```bash
git clone https://github.com/dooboostore-robotics/picam-srf.git && cd picam-srf
```

### 3. 구성 (configure)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

이 드라이버는 [srf-engine](https://github.com/dooboostore-robotics/srf-engine) 이 필요합니다. 이 저장소 옆에 체크아웃이 있으면 (`../srf-engine`, 또는 `-DSRF_ENGINE_DIR=/path`) 그걸 쓰고, 없으면 첫 configure 때 GitHub 에서 받아오므로 (`-DSRF_ENGINE_GIT_TAG=main`) 네트워크 연결이 필요합니다. `picam_srf: device enabled (libcamera …)` 또는 `libcamera not found — device disabled (interface and node still build)` 가 나옵니다.

### 4. 빌드

```bash
cmake --build build -j 4
```

### 5. 테스트

```bash
ctest --test-dir build --output-on-failure
```

`100% tests passed, 0 tests failed out of 1` 이 나와야 합니다 (`picam_srf_tests`: 센서 모드, 시각, JPEG, node).

### 6. 실행해 보기

```bash
SRF_TEST_FILTER=picam_node ./build/picam_srf_tests
```

`PicamNode` 를 카메라 대역 ([tests/fake_picam.hpp](tests/fake_picam.hpp)) 으로 돌립니다. 센서의 시각이 붙은 JPEG 을 내는지, 도는 동안 켜고 꺼지는지, 늦은 영상을 버리는지, 무엇이 잘못됐는지 알려 주는지, 조용해진 카메라를 다시 여는지 확인합니다. `[ OK ] picam_node_…` 여덟 줄과 `all tests passed (8 ran)` 이 나와야 합니다. 카메라가 있으면 [라즈베리파이에서 할 일](#라즈베리파이에서-할-일)을 따라 하고, [srf 프로젝트에서 사용하기](#srf-프로젝트에서-사용하기)에 나온 대로 node 를 만드세요.

### 7. 내 프로젝트에서 사용하기

CMake FetchContent 를 쓰면 손으로 clone 할 것이 없습니다 (프로젝트에 이미 `srf_engine::srf_engine` 이 없으면 srf-engine 도 함께 받아옵니다):

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_robot LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)

include(FetchContent)
FetchContent_Declare(picam_srf GIT_REPOSITORY https://github.com/dooboostore-robotics/picam-srf.git GIT_TAG main GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(picam_srf)

add_executable(my_robot main.cpp)
target_link_libraries(my_robot PRIVATE picam_srf::picam_srf)
if(TARGET picam_srf::device)              # libcamera 를 찾았을 때
  target_link_libraries(my_robot PRIVATE picam_srf::device)
  target_compile_definitions(my_robot PRIVATE MY_ROBOT_HAS_PICAM=1)
endif()
```

또는 srf-engine 옆에 git submodule 로 넣고 engine 부터 `add_subdirectory` 하세요 ([srf-examples](https://github.com/dooboostore-robotics/srf-examples) 가 쓰는 방식).

`GIT_TAG main` 은 최신 커밋을 따라갑니다. 재현 가능한 빌드가 필요하면 커밋 해시로 고정하세요. node 를 만드는 코드는 다음 섹션에 있습니다.

### 8. 문제 해결

무엇이 잘못됐는지는 node 가 로그와 `diagnostics` (뷰어 패널) 에 적습니다:

| 문구 | 할 일 |
|---|---|
| `no camera found - …` | [라즈베리파이에서 할 일](#라즈베리파이에서-할-일)을 1번부터 따라 하세요. 카메라는 켤 때 찾으므로, 나중에 꽂았으면 다시 켜야 합니다. |
| `camera '1' not found - there is …` | `camera` 를 나열된 번호나 id 로 바꾸세요. |
| `the camera is in use by another program - …` | 다른 프로그램 (`rpicam-…`, ROS 카메라 node, 또 하나 켜진 로봇 프로그램) 을 끄세요. |
| `… is not a Raspberry Pi camera module on the camera port` | libcamera 가 USB 카메라 같은 다른 것을 찾았습니다. `camera` 로 맞는 것을 고르세요. |
| `… cannot deliver RGB images of …` | `width` 와 `height` 를 다른 값으로 바꾸세요. |
| `no memory for the images - …` | 더 작은 크기를 고르세요. |
| `the camera sends no images - …` | 케이블이 헐겁거나 상했습니다. node 가 몇 초마다 카메라를 다시 엽니다. |
| `images older than 0.5 s are dropped (late_frames) - …` | 컴퓨터가 못 따라갑니다: 크기나 `fps` 를 줄이세요. |
| `connected, everything is off` | 고장이 아닙니다: node 에서 두 topic 을 모두 껐습니다. |

상태가 `ok` 인데 `dropped_frames` 가 늘면 카메라 쪽에서 장을 건너뛴 것입니다. 대개 컴퓨터가 바쁠 때입니다.

빌드:

- **`Could NOT find JPEG`** — `libjpeg-dev` 를 설치하세요.
- **`libcamera not found — device disabled`** — libcamera 가 없는 컴퓨터에서는 정상입니다. 라즈베리파이에서는 `libcamera-dev` 와 `pkg-config` 를 설치하고, 다른 자리에 깔았으면 `PKG_CONFIG_PATH` 를 주세요.
- **`CMake 3.25 or higher is required`** — CMake 가 너무 오래됐습니다. [Kitware APT 저장소](https://apt.kitware.com/)에서 새 버전을 설치하세요.
- **첫 configure 가 `srf_engine` 에서 멈추거나 실패함** — GitHub 에서 srf-engine 을 clone 하는 중입니다. 네트워크를 확인하거나, 이 저장소 옆에 직접 clone 한 뒤 다시 configure 하세요.

## srf 프로젝트에서 사용하기

[시작하기 › 7](#7-내-프로젝트에서-사용하기) 처럼 라이브러리를 빌드에 추가한 뒤 node 를 만듭니다:

```cpp
#include "picam_srf/nodes/picam_node.hpp"
#include "picam_srf/picam_device.hpp"

picam_srf::PicamDevice::Options options;  // 장치 기본값은 아래 표
picam_srf::PicamNode camera(context, std::make_unique<picam_srf::PicamDevice>(options));
```

| Node parameter | 기본값 | 의미 |
|---|---|---|
| `enable_compressed` | `true` | JPEG 영상을 낸다. 실행 중 변경 가능 |
| `enable_raw` | `false` | 압축하지 않은 영상을 낸다. 실행 중 변경 가능 |
| `jpeg_quality` | `70` | 1 ~ 100. 실행 중 변경 가능 |
| `camera_name` | `camera` | 아래 세 이름의 앞머리 (읽기 전용) |
| `compressed_topic` / `raw_topic` | `<camera_name>/image_raw/compressed` / `<camera_name>/image_raw` | topic 이름. 직접 적으면 그것이 이깁니다 (읽기 전용) |
| `frame_id` | `<camera_name>_optical_frame` | 렌즈의 frame: z 앞, x 오른쪽, y 아래 (읽기 전용) |
| `diagnostics_period` / `data_timeout` | `1.0` / `1.0` s | 상태 보고 간격. 이만큼 영상이 없으면 상태가 경고입니다. 실행 중 변경 가능 |
| `diagnostics_name` | `Picam` | `diagnostics` 상태에 쓰이는 이름. 실행 중 변경 가능 |

| `PicamDevice::Options` | 기본값 | 의미 |
|---|---|---|
| `camera` | `"0"` | libcamera 목록의 번호 또는 id |
| `width`, `height` | `640`, `480` | 영상 크기 |
| `fps` | `15` | 고정 프레임 속도 |
| `exposure_time` | `0` | µs. 0 = 자동 노출 · 자동 게인 |
| `analogue_gain` | `1.0` | `exposure_time` 을 줄 때만 |

node 는 자기 상태를 1초마다 `diagnostics` 로 publish 합니다: connected, camera (센서, 크기, 센서 모드), camera_fps, compressed_rate · raw_rate (Hz, 끄면 `off`), dropped_frames, late_frames, exposure_ms, analogue_gain, image_age (s).

node 는 **TF 를 내지 않습니다**: `camera_optical_frame` 의 자리는 로봇의 URDF 가 정합니다.

### 왜 640×480, 15 fps 인가

- 640×480 은 TurtleBot3 가 이 카메라를 켜는 크기이고, 15 fps 와 JPEG 품질 70 은 realsense-srf 의 기본값입니다: 한 로봇의 두 카메라가 비슷하게 움직입니다.
- 크기 조절과 색 변환은 영상 처리기가 합니다. CPU 에 남는 일은 libjpeg 로 한 코어에서 하는 JPEG 인코딩입니다. **잰 값이 아니라 어림입니다:** 라즈베리파이 4 라면 1초에 15장에 네 코어의 몇 % 쯤일 것입니다 (PC 에서 한 장에 약 1 ms, 라즈베리파이 4 의 코어는 5 ~ 10배 느리다고 보았습니다). 올리기 전에 자기 것에서 `top` 을 보세요.
- 하드웨어 인코더는 쓰지 않습니다. 라즈베리파이 4 에는 있지만 라즈베리파이 5 는 [영상을 소프트웨어로 인코딩](https://www.raspberrypi.com/documentation/computers/camera_software.html#rpicam-vid)하므로, 이 방식이면 둘에서 똑같이 됩니다.

### topic 켜고 끄기

topic 하나하나를 node 가 도는 동안 표준 parameter service `<node>/set_parameters` 로 켜고 끌 수 있습니다. 끈 것은 인코딩하지 않고, 둘 다 끄면 복사도 하지 않습니다. 카메라는 계속 돌므로 다시 켜면 노출이 맞은 채로 바로 나오고, 끈 것을 고장으로 알리지 않습니다. 다른 srf 드라이버처럼, 켠 topic 은 듣는 곳이 없어도 인코딩합니다.

- 뷰어에서: Picam 패널의 버튼 (웹, Qt) 이나 Picam 화면의 `1`, `2` 와 Enter (터미널) — [뷰어 플러그인](#뷰어-플러그인) 참고.
- 코드에서 (같은 머신이든 다른 머신이든):

```cpp
#include "srf_engine/msgs.hpp"
#include "srf_engine/parameter_rpc.hpp"

using namespace srf_engine::msgs::rcl_interfaces;
SetParametersRequest request;
request.parameters.push_back({"enable_raw", srf_engine::parameter_value_message(true)});
context.services().call<SetParametersRequest, SetParametersResponse>("picam/set_parameters", request);
```

### 시각

libcamera 는 프레임마다 그 프레임이 시작한 때를 켜진 뒤로 센 시간으로 찍습니다. node 는 프레임마다 두 시계를 함께 읽어 그 순간을 시스템 시각으로 옮깁니다. 그래서 네트워크로 시계를 맞춘 뒤에도 바로 맞습니다. 프레임의 시작, 곧 첫 줄의 시각이며 그림 가운데의 시각이 아닙니다. 0.5초보다 오래된 영상은 버립니다.

### SLAM 에 쓸 때

- **롤링 셔터.** Global Shutter Camera 말고는 모두 그림을 한 줄씩 읽습니다. Camera Module 2 는 위에서 아래까지 길게는 24 ms (1 / 41 fps) 입니다. 로봇이 도는 동안 세로선이 기웁니다: 1 rad/s 로 돌면 1.4° 까지, 640 화소에서 14 화소입니다. 천천히 돌거나 Global Shutter Camera 를 쓰세요.
- **자동 노출** 은 프레임 하나만큼 (15 fps 면 67 ms) 길어질 수 있어 실내에서 움직이면 그림이 번지고, 영상마다 밝기도 달라집니다. `fps` 를 30 으로 하면 반으로 줄고, `exposure_time` 으로 고정할 수도 있습니다.
- Camera Module 3 의 렌즈는 움직이지 않습니다: libcamera 가 놓은 자리에 둡니다. 초점을 맞추면 카메라의 기하가 바뀌기 때문입니다.
- `CameraInfo` 가 없으므로 쓰는 쪽이 렌즈를 알아야 합니다. 예를 들어 위의 화각으로.

## 뷰어 플러그인

[srf-viz](https://github.com/dooboostore-robotics/srf-viz) 뷰어용 선택 플러그인입니다. topic 과 parameter service 만 쓰고 장치에는 손대지 않으므로, 다른 머신의 뷰어에서도 동작합니다. 3초 동안 아무것도 오지 않으면 "no data" 로 표시합니다.

- **메인 탭** (웹, Qt) — 실시간 영상입니다. 탭이 보이는 동안만 받습니다. JPEG topic 을 보고, 원본만 켜 두었으면 원본을 봅니다. 옆에는 최근 10 · 30 · 60 초의 그래프가 있습니다 (멈춤 단추): 찍은 · 보낸 · 받은 초당 장수, 영상의 나이, 한 장 크기, 그리고 카메라가 알려 주면 노출. 영상이 없으면 왜 없는지와 할 일을 알려 줍니다.
- **오른쪽 패널** (웹, Qt) — 상태: 레벨과 메시지, 카메라와 fps, topic 마다 초당 장수, 빠진 장, 노출, 영상의 나이. 그 아래 설정: 읽을 topic (로봇이 내는 것 가운데 고르거나 직접 적습니다. 다음에도 남습니다), `jpeg_quality`, topic 마다 켜고 끄는 스위치 (node 의 `enable_*` parameter).
- **터미널** — 같은 상태와 스위치가 있는 화면 하나. 영상과 그래프는 없습니다.

| 뷰어 | 라이브러리 (`viz/`) | 뷰어 main 에서 등록 | Plugin id |
|---|---|---|---|
| Qt | `picam_srf::viz_qt` (`viz/qt/picam_srf_qt_plugin.hpp`) | `picam_srf::viz::register_qt_plugin(registry);` | `picam` (탭과 dock "Picam") |
| 터미널 | `picam_srf::viz_tui` (`viz/tui/picam_plugin.hpp`) | `registry.add("picam", [] { return std::make_unique<picam_srf::viz::PicamTuiPlugin>(); });` | `picam` (메인 메뉴, 키 `e` → "Picam" 화면) |
| 웹 | `picam_srf::viz_web` (`viz/web/picam_srf_web_plugin.hpp`) | `picam_srf::viz::register_web_plugin(registry);` | `picam` (탭과 panel "Picam") |

각 `register_*_plugin` 과 `PicamTuiPlugin` 은 이름 둘을 선택 인자로 받습니다: node 의 `diagnostics_name` (기본값 `"Picam"`) 과 스위치가 쓸 node 이름 (기본값 `"picam"`)입니다.

Qt 와 웹은 처음에 읽을 JPEG topic (기본값 `"camera/image_raw/compressed"`. 원본은 여기서 `/compressed` 를 뺀 것) 도 받습니다. 사용자가 패널에서 고른 것이 이깁니다. [realsense-srf](https://github.com/dooboostore-robotics/realsense-srf) 웹 플러그인의 **RealSense Camera** 탭도 같은 영상을 보여 줄 수 있습니다: `.color_topic = "camera/image_raw/compressed"` 를 줍니다.

각 라이브러리는 해당 srf-viz target (`srf_viz::qt`, `srf_viz::tui`, `srf_viz::web`) 이 있을 때만 빌드됩니다. 앱 뷰어가 직접 `viz/` 를 추가합니다 — 여러 번 추가해도 안전합니다:

```cmake
add_subdirectory(<path>/picam-srf/viz ${CMAKE_CURRENT_BINARY_DIR}/picam_srf_viz)
target_link_libraries(my_viz_web PRIVATE picam_srf::viz_web)   # 또는 picam_srf::viz_qt · picam_srf::viz_tui
```

이 저장소의 `CMakeLists.txt` 도 마지막에 `add_subdirectory(viz)` 가 있어서, srf-viz 가 드라이버보다 먼저 추가돼 있으면 플러그인을 빌드합니다.

## 시뮬레이터

`sim/` 에 [srf-simulator](https://github.com/dooboostore-robotics/srf-simulator) 용 카메라가 있습니다: `picam_srf::sim::SimulatedPicam` 이 `PicamCamera` 를 구현하므로 똑같은 `PicamNode` 가 시뮬레이션 시각으로 그 위에서 돕니다.

```cmake
add_subdirectory(<path>/picam-srf/sim ${CMAKE_CURRENT_BINARY_DIR}/picam_srf_sim)  # srf-simulator 뒤에
target_link_libraries(my_simulator PRIVATE picam_srf::sim)
```

```cpp
#include "picam_srf/nodes/picam_node.hpp"
#include "picam_srf/sim/simulated_picam.hpp"

picam_srf::sim::SimulatedPicamOptions options;
options.module = picam_srf::sim::Module::v2();
options.urdf_path = "robot.urdf";  // camera_optical_frame 링크가 있어야 합니다. 이름이 다르면 options.link
picam_srf::sim::SimulatedPicam sim_camera(options);  // simulator.add_plugin(...) 으로 붙이거나, CameraMount 에 attach()
picam_srf::PicamNode camera(context, sim_camera);
```

| 모듈 | 센서 전체의 가로 화각 | 출처 |
|---|---|---|
| `Module::v1()` | 53.50° | Module 1 이 단종되기 전의 라즈베리파이 하드웨어 사양 ([그때 문서](https://github.com/raspberrypi/documentation/blob/30e5e9f237dda1363499f56073c54468524dfdf7/documentation/asciidoc/accessories/camera/camera_hardware.adoc)) |
| `Module::v2()` | 62.2° | [하드웨어 사양](https://www.raspberrypi.com/documentation/accessories/camera.html#hardware-specification) |
| `Module::v3()` | 66° | 같은 곳 |
| `Module::v3_wide()` | 102° | 같은 곳 |
| `Module::hq(focal_length_mm)` | 2 · atan(너비 / 2 / 초점거리), 6 mm 면 55° | 같은 곳의 센서 너비 6.287 mm |

공개된 각도이고, 실물을 보정한 값이 아닙니다. 세로 화각은 센서 모양에서 나오며 공개된 값과 1° 안으로 맞습니다 (Module 3 Wide 는 3°: 렌즈가 핀홀이 아니기 때문). 프레임 속도는 로봇의 `CameraMount` 가 부르는 주기입니다.

| 효과 | 흉내 |
|---|---|
| 화각, 영상 비율 때문에 잘리는 옆 | 냄 |
| 화소 잡음, 어두운 모서리 | 냄. 렌더러의 것이고 세기는 시뮬 RealSense 와 같습니다. 라즈베리파이 카메라로 잰 값이 아닙니다 |
| 움직임 번짐, 자동 노출 | 안 냄. realsense-srf 의 시뮬 카메라에 둘 다 있지만 그 클래스 안에 있습니다. srf-simulator 로 옮겨 두 카메라가 같이 쓰는 것이 맞습니다 |
| 롤링 셔터 | 안 냄. 첫 줄에서 끝 줄까지의 시간은 위쪽 한계만 알고 (Module 2 는 24 ms, Module 3 은 18 ms: 그 모드의 가장 빠른 속도로 한 프레임) 잰 값이 없으며, srf 에서 이 카메라로 SLAM 을 하는 곳이 아직 없습니다. 진짜 로봇은 도는 동안 시뮬보다 나쁩니다 |
| 렌즈 왜곡 | 안 냄. Module 3 Wide 에서 가장 큽니다 |

## 확인한 것

| | |
|---|---|
| 카메라 대역으로 돌려 봄 | node, 뷰어 플러그인, 시뮬 카메라 |
| PC 에서 libcamera 0.7.0 의 *가상* 카메라로 돌려 봄 | `PicamDevice` 의 열기, 받기, 멈추기, 다시 붙기, 한 프로그램에서 카메라 둘, 시각. 화소 형식은 바꿔서 했습니다 (가상 카메라에는 RGB 가 없음) |
| 컴파일만 | `PicamDevice` 그대로, libcamera 0.2.0 (Ubuntu 24.04) 과 0.7.0 (Ubuntu 26.04), x86-64 |
| 문서로만 | 진짜 라즈베리파이에 관한 모든 것: 센서 모드, 색 (빨강과 파랑이 바뀌지 않는지), 노출, CPU, 카메라 둘을 같이 쓰기 |

## 디렉터리 구조

```
include/picam_srf/  picam_camera.hpp  picam_device.hpp  frame_encode.hpp  capture_math.hpp  nodes/picam_node.hpp
src/                같은 짜임
tests/              test_capture_math.cpp  test_frame_encode.cpp  test_picam_node.cpp  fake_picam.hpp  test_images.hpp
sim/                srf-simulator 용 시뮬 카메라 — "시뮬레이터" 참고
viz/                뷰어 플러그인: core/ qt/ tui/ web/ (+ web/www/plugins/picam.js) — "뷰어 플러그인" 참고
```

## 라이선스

MIT — [LICENSE](LICENSE) 참고.
