[English](README.md) · 한국어

# picam-srf

**카메라를 꽂으면 영상이 온다.** 라즈베리파이 카메라 모듈의 드라이버다. Wi-Fi로 보낼 만큼 작은 JPEG에 센서가 찍은 시각을 붙인다. [소개 페이지](https://dooboostore-robotics.github.io/package/picam-srf).

![바닥 가까이 단 카메라가 본 방](docs/images/front/hero.jpg)

*로봇 앞에 단 시뮬레이션 카메라가 본 것. 진짜 라즈베리파이로는 아직 해 보지 않았다.*

| ROS 2도 OpenCV도 없이 | 보는 것만 보낸다 | 무엇이 문제인지 말한다 |
|---|---|---|
| libcamera로 카메라를 읽는다. 만들 노드는 `PicamNode` 하나다. | JPEG과 원본 영상이 따로 토픽이다. 도는 중에 켜고 끈다. | 조용해진 카메라는 다시 열고, 까닭은 `diagnostics`에 적는다. |

## 해 보기: 카메라 없이

시험 프로그램이 카메라 자리에 대역을 넣고 진짜 노드를 돌린다:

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

먼저 깔 것은 [시작하기](#시작하기)에 있다. 카메라는 [라즈베리파이에서 할 일](#라즈베리파이에서-할-일)을 본다.

## 무엇이 들어 있나

ROS 2 스타일의 C++ 로보틱스 프레임워크 [srf](https://github.com/dooboostore-robotics/srf) 용 라즈베리파이 카메라 드라이버다. 카메라 모듈을 카메라 포트 (CSI) 에 꽂으면 영상이 srf 토픽으로 들어온다 — Wi-Fi 로 보낼 만큼 작은 JPEG 이고, 센서가 찍은 시각이 붙는다. 카메라는 [libcamera](https://libcamera.org) 로 읽는다. ROS 2 도 OpenCV 도 필요 없다.

**진짜 라즈베리파이로는 아직 확인하지 않았다.** [확인한 것](#확인한-것)을 본다.

## 지원 카메라

| 카메라 | 센서 | 드라이버가 고르는 전체 화면 모드 | 화각 (가로 × 세로) | Ubuntu 26.04 의 libcamera 0.7.0 |
|---|---|---|---|---|
| Camera Module 1 | OV5647 | 1296×972 | 53.5° × 41.4° | 됨 |
| Camera Module 2 | IMX219 | 1640×1232 (41 fps 까지) | 62.2° × 48.8° | 됨 |
| 2026년 11월부터 만든 Camera Module 2 | IMX355 | — | 위와 같음 | **안 됨** (튜닝 파일이 없음). 최신으로 올린 Raspberry Pi OS 를 써야 한다 |
| Camera Module 3 | IMX708 | 2304×1296 (56 fps 까지) | 66° × 41° | 됨 |
| Camera Module 3 Wide | IMX708 | 2304×1296 (56 fps 까지) | 102° × 67° | 됨 |
| HQ Camera | IMX477 | 2028×1520 (40 fps 까지) | 렌즈에 따라 | 됨 |
| Global Shutter Camera | IMX296 | 1456×1088 (60 fps 까지) | 렌즈에 따라 | 됨 |

(모드와 각도는 라즈베리파이의 [하드웨어 사양](https://www.raspberrypi.com/documentation/accessories/camera.html#hardware-specification)과 리눅스 드라이버에서, 마지막 칸은 Ubuntu `libcamera-ipa` 패키지에 든 파일에서 옮겼다. 이 드라이버로 꽂아 본 것은 아직 없다.)

그냥 두면 libcamera 는 영상 크기에 가장 가까운 센서 모드를 고르는데, 모듈에 따라 그 모드는 가운데만 잘라 낸 것이다: Camera Module 2 를 640×480 으로 쓰면 2.5배 확대가 된다. 그래서 드라이버는 전체 화면을 보는 가장 작은 모드를 달라고 한다.

영상의 가로세로 비가 센서와 다르면 찌그러뜨리지 않고 옆을 잘라 낸다: Camera Module 3 은 16:9 라 640×480 이면 66° 가 아니라 52° 를 본다. 768×432 를 써야 한다.

USB 카메라는 지원하지 않는다.

| 계층 | 클래스 | 하는 일 |
|---|---|---|
| **노드** | `picam_srf::PicamNode` | **직접 만드는 건 이것 하나뿐이다.** 카메라를 자기 스레드에서 열고 (멈추면 다시 열고), 자기 상태를 낸다. srf 파라미터로 설정한다. |
| 센서 | `picam_srf::PicamSensor` | 노드가 만든다: `context.devices()` 에 들어가는 `device::Sensor`. 가장 새 영상을 가져와 인코딩해서 내고, 기다리지 않는다. |
| 장치 | `picam_srf::PicamHardware` | libcamera 로 여는 진짜 카메라. 크기 조절과 RGB 변환은 라즈베리파이의 영상 처리기가 하고, 노드가 달라고 할 때만 복사한다. |
| 장치 인터페이스 | `picam_srf::PicamBaseHardware` | 노드가 상대하는 것. 구현하면 대역을 꽂을 수 있다. |
| 시뮬레이터 | `picam_srf::simulator::SimulatedPicamHardware` | srf-simulator 로 그리는 대역. 모듈마다 화각이 다르다. [시뮬레이터](#시뮬레이터) 참고. |
| 도우미 | `frame_encode.hpp`, `capture_math.hpp` | JPEG 인코딩 (libjpeg), 센서 모드 고르기와 시각 계산. 순수 함수이고 단위 테스트가 있다. |

인터페이스 · 노드 · 도우미는 libcamera 없이 빌드되므로 어느 컴퓨터에서나 빌드하고 시험할 수 있다. `PicamHardware` 만 libcamera 가 필요하다.

## 흐름

```mermaid
flowchart LR
    C["카메라 모듈<br/>CSI"] --> L["libcamera<br/>크기 · RGB"]
    L --> D["PicamHardware<br/>최신 프레임"]
    D --> N["PicamSensor<br/>JPEG"]
    S["시뮬레이터"] -.-> N
    N -->|image_raw/compressed<br/>image_raw| V["뷰어<br/>검출기"]
    N -->|diagnostics| H["상태 패널"]
```

짜임 · 스레드 · 프레임 하나의 길 · 영상이 끊겼을 때: [architecture](docs/architecture_KO.md). 무엇을 확인했고 무엇을 아직 재지 않았나: [확인한 것](#확인한-것), [잰 값](#잰-값).

## 라즈베리파이에서 할 일

1. 전원을 끄고, 리본 케이블을 **CSI** 나 **CAM** 이라고 적힌 포트에 (DSI 아님) 접점 방향을 맞춰 꽂고, 다시 켠다.
2. libcamera 와 확인용 프로그램을 설치한다:
   - **Raspberry Pi OS**: `sudo apt install libcamera-dev rpicam-apps` (라즈베리파이가 고친 libcamera, 지원이 가장 넓다).
   - **Ubuntu 26.04**: `sudo apt install libcamera-dev libcamera-ipa rpicam-apps`.
   - **Ubuntu 24.04**: libcamera 패키지 둘은 같지만 `rpicam-apps` 가 없다 (`libcamera-tools` 의 `cam -l` 이 카메라를 보여 준다). libcamera 가 0.2.0 이라 라즈베리파이 5 는 안 되니, 거기서는 [라즈베리파이의 libcamera](https://github.com/raspberrypi/libcamera) 를 빌드한다.
3. 로봇을 돌리는 사용자가 `video` 그룹에 있어야 한다: `sudo usermod -aG video $USER` 하고 다시 로그인한다.
4. `rpicam-hello --list-cameras` (또는 `cam -l`) 에 카메라가 나와야 한다. 거기 없으면 이 드라이버도 못 찾는다.
5. 카메라를 쓰는 다른 프로그램을 모두 끈다. 한 번에 하나만 쓸 수 있다.

## 토픽

| 토픽 (기본값) | 타입 | 내는 때 |
|---|---|---|
| `camera/image_raw/compressed` | `Image`, encoding `jpeg` | `enable_compressed` (**기본으로 켜짐**) |
| `camera/image_raw` | `Image`, encoding `rgb8` | `enable_raw` (기본으로 꺼짐: 640×480, 15 fps 면 14 MB/s 라 Wi-Fi 에는 너무 크다) |
| `camera/camera_info` | — | 내지 않음: 드라이버에 렌즈 보정값이 없다 |
| `diagnostics` | `DiagnosticArray` | 1초마다 |

두 영상 모두 프레임은 `camera_optical_frame`, 시각은 센서가 찍은 때다. `rgb8` 은 줄 끝에 빈 바이트가 있을 수 있으니 `step` 을 써야 한다.

**이름.** 토픽과 설정 이름은 TurtleBot3 가 이 카메라에 쓰는 ROS 2 노드인 [camera_ros](https://github.com/christianrauch/camera_ros) 를 따른다: 그 노드의 이름이 `camera` 라 `camera/image_raw` 와 `camera/image_raw/compressed` 로 낸다. srf 의 노드는 장치 이름으로 부르므로, 여기서는 realsense-srf 처럼 앞머리를 파라미터 `camera_name` 으로 둔다. RealSense 는 `camera/color/…` 와 `camera/depth/…` 로 내므로 한 로봇에서 둘을 같이 돌릴 수 있다.

### 카메라 두 대

라즈베리파이 5 에는 카메라 포트가 둘 있다. 장치와 노드를 하나씩 만든다:

```cpp
#include "picam_srf/nodes/picam_node.hpp"
#include "picam_srf/hardware/picam_hardware.hpp"

picam_srf::PicamHardware::Options left, right;
right.camera = "1";
picam_srf::PicamNode left_camera(context, std::make_unique<picam_srf::PicamHardware>(left), "picam_left",
                                 {{"camera_name", std::string("left")}, {"diagnostics_name", std::string("Picam left")}});
picam_srf::PicamNode right_camera(context, std::make_unique<picam_srf::PicamHardware>(right), "picam_right",
                                  {{"camera_name", std::string("right")}, {"diagnostics_name", std::string("Picam right")}});
context.devices().start();  // 한 번, 마지막 노드 뒤에: 이제 영상을 읽는다
```

둘이 찍는 때는 맞추지 않는다. 번호 차례는 libcamera 가 정한다. `camera` 에 `rpicam-hello --list-cameras` 가 보여 주는 id 를 적으면 늘 같은 카메라다.

## 시작하기

블록을 순서대로 복사해 실행한다 — 카메라는 없어도 된다. 3 ~ 6 단계는 Ubuntu 24.04 (GCC 13, CMake 3.28) 에서 실행해 확인했다. macOS 는 아직 해 보지 않았다.

### 1. 준비물

CMake 3.25 이상, C++20 컴파일러, git, zlib · zstd · libsodium (srf-engine 용), libjpeg. libcamera (0.2 이상) 는 선택이다: 진짜 카메라 (`picam_srf::hardware`) 만 필요로 한다.

- **Ubuntu / Raspberry Pi OS** — 패키지 `build-essential`, `cmake`, `git`, `zlib1g-dev`, `libzstd-dev`, `libsodium-dev`, `libjpeg-dev`, 라즈베리파이에서는 `pkg-config` 와 `libcamera-dev` 도.
- **macOS** — Xcode Command Line Tools, CMake, `zstd`, `libsodium`, `jpeg-turbo`. 진짜 카메라는 빠진다.

### 2. 소스 받기

```bash
git clone https://github.com/dooboostore-robotics/picam-srf.git && cd picam-srf
```

### 3. 구성 (configure)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

이 드라이버는 [srf-engine](https://github.com/dooboostore-robotics/srf-engine) 이 필요하다. 이 저장소 옆에 체크아웃이 있으면 (`../srf-engine`, 또는 `-DSRF_ENGINE_DIR=/path`) 그걸 쓰고, 없으면 첫 configure 때 GitHub 에서 받아오므로 (`-DSRF_ENGINE_GIT_TAG=main`) 네트워크 연결이 필요하다. `picam_srf: device enabled (libcamera …)` 또는 `libcamera not found — device disabled (interface and node still build)` 가 나온다.

### 4. 빌드

```bash
cmake --build build -j 4
```

### 5. 테스트

```bash
ctest --test-dir build --output-on-failure
```

`100% tests passed, 0 tests failed out of 1` 이 나와야 한다 (`picam_srf_tests`: 센서 모드, 시각, JPEG, 노드).

### 6. 실행해 보기

```bash
SRF_TEST_FILTER=picam_node ./build/picam_srf_tests
```

`PicamNode` 를 카메라 대역 ([tests/fake_picam.hpp](tests/fake_picam.hpp)) 으로 돌린다. 센서의 시각이 붙은 JPEG 을 내는지, 도는 동안 켜고 꺼지는지, 늦은 영상을 버리는지, 무엇이 잘못됐는지 알려 주는지, 조용해진 카메라를 다시 여는지 확인한다. `[ OK ] picam_node_…` 아홉 줄과 `all tests passed (9 ran)` 이 나와야 한다. 카메라가 있으면 [라즈베리파이에서 할 일](#라즈베리파이에서-할-일)을 따라 하고, [srf 프로젝트에서 사용하기](#srf-프로젝트에서-사용하기)에 나온 대로 노드를 만든다.

### 7. 내 프로젝트에서 사용하기

CMake FetchContent 를 쓰면 손으로 clone 할 것이 없다 (프로젝트에 이미 `srf_engine::srf_engine` 이 없으면 srf-engine 도 함께 받아온다):

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_robot LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)

include(FetchContent)
FetchContent_Declare(picam_srf GIT_REPOSITORY https://github.com/dooboostore-robotics/picam-srf.git GIT_TAG main GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(picam_srf)

add_executable(my_robot main.cpp)
target_link_libraries(my_robot PRIVATE picam_srf::picam_srf)
if(TARGET picam_srf::hardware)              # libcamera 를 찾았을 때
  target_link_libraries(my_robot PRIVATE picam_srf::hardware)
  target_compile_definitions(my_robot PRIVATE MY_ROBOT_HAS_PICAM=1)
endif()
```

또는 srf-engine 옆에 git submodule 로 넣고 engine 부터 `add_subdirectory` 한다 ([srf-examples](https://github.com/dooboostore-robotics/srf-examples) 가 쓰는 방식).

`GIT_TAG main` 은 최신 커밋을 따라간다. 재현 가능한 빌드가 필요하면 커밋 해시로 고정한다. 노드를 만드는 코드는 다음 섹션에 있다.

### 8. 문제 해결

무엇이 잘못됐는지는 노드가 로그와 `diagnostics` (뷰어 패널) 에 적는다:

| 문구 | 할 일 |
|---|---|
| `no camera found - …` | [라즈베리파이에서 할 일](#라즈베리파이에서-할-일)을 1번부터 따라 한다. 노드는 3초마다 다시 찾지만, 라즈베리파이 자체는 켜질 때만 카메라를 찾는다. 케이블을 꽂은 뒤 라즈베리파이를 다시 켠다. |
| `camera '1' not found - there is …` | `camera` 를 나열된 번호나 id 로 바꾼다. |
| `the camera is in use by another program - …` | 다른 프로그램 (`rpicam-…`, ROS 카메라 노드, 또 하나 켜진 로봇 프로그램) 을 끈다. |
| `… is not a Raspberry Pi camera module on the camera port` | libcamera 가 USB 카메라 같은 다른 것을 찾았다. `camera` 로 맞는 것을 고른다. |
| `… cannot deliver RGB images of …` | `width` 와 `height` 를 다른 값으로 바꾼다. |
| `no memory for the images - …` | 더 작은 크기를 고른다. |
| `the camera sends no images - …` | 케이블이 헐겁거나 상했다. 노드가 3초마다 카메라를 다시 연다. |
| `images older than 0.5 s are dropped (late_frames) - …` | 컴퓨터가 못 따라간다: 크기나 `fps` 를 줄인다. |
| `connected, everything is off` | 고장이 아니다: 노드에서 두 토픽을 모두 껐다. |

상태가 `ok` 인데 `dropped_frames` 가 늘면 카메라 쪽에서 장을 건너뛴 것이다. 대개 컴퓨터가 바쁠 때다.

빌드:

- **`Could NOT find JPEG`** — `libjpeg-dev` 를 설치한다.
- **`libcamera not found — device disabled`** — libcamera 가 없는 컴퓨터에서는 정상이다. 라즈베리파이에서는 `libcamera-dev` 와 `pkg-config` 를 설치하고, 다른 자리에 깔았으면 `PKG_CONFIG_PATH` 를 준다.
- **`CMake 3.25 or higher is required`** — CMake 가 너무 오래됐다. [Kitware APT 저장소](https://apt.kitware.com/)에서 새 버전을 설치한다.
- **첫 configure 가 `srf_engine` 에서 멈추거나 실패함** — GitHub 에서 srf-engine 을 clone 하는 중이다. 네트워크를 확인하거나, 이 저장소 옆에 직접 clone 한 뒤 다시 configure 한다.

## srf 프로젝트에서 사용하기

[시작하기 › 7](#7-내-프로젝트에서-사용하기) 처럼 라이브러리를 빌드에 추가한 뒤 노드를 만든다:

```cpp
#include "picam_srf/nodes/picam_node.hpp"
#include "picam_srf/hardware/picam_hardware.hpp"

picam_srf::PicamHardware::Options options;  // 장치 기본값은 아래 표
picam_srf::PicamNode camera(context, std::make_unique<picam_srf::PicamHardware>(options));
context.devices().start();  // 한 번, 마지막 노드 뒤에 (srf_engine/device/device_manager.hpp). 노드를 없애기 전에 stop()
```

| 노드 파라미터 | 기본값 | 의미 |
|---|---|---|
| `enable_compressed` | `true` | JPEG 영상을 낸다. 실행 중 변경 가능 |
| `enable_raw` | `false` | 압축하지 않은 영상을 낸다. 실행 중 변경 가능 |
| `jpeg_quality` | `70` | 1 ~ 100. 실행 중 변경 가능 |
| `period` | `0.01` s | 센서 루프가 새 영상을 찾는 주기. 도는 중에 바꿀 수 있다 |
| `camera_name` | `camera` | 아래 세 이름의 앞머리 (읽기 전용) |
| `compressed_topic` / `raw_topic` | `<camera_name>/image_raw/compressed` / `<camera_name>/image_raw` | 토픽 이름. 직접 적으면 그것이 이긴다 (읽기 전용) |
| `frame_id` | `<camera_name>_optical_frame` | 렌즈의 프레임: z 앞, x 오른쪽, y 아래 (읽기 전용) |
| `diagnostics_period` / `data_timeout` | `1.0` / `1.0` s | 상태 보고 간격. 이만큼 영상이 없으면 상태가 경고다. 실행 중 변경 가능 |
| `diagnostics_name` | `Picam` | `diagnostics` 상태에 쓰이는 이름. 실행 중 변경 가능 |

| `PicamHardware::Options` | 기본값 | 의미 |
|---|---|---|
| `camera` | `"0"` | libcamera 목록의 번호 또는 id |
| `width`, `height` | `640`, `480` | 영상 크기 |
| `fps` | `15` | 고정 프레임 속도 |
| `exposure_time` | `0` | µs. 0 = 자동 노출 · 자동 게인 |
| `analogue_gain` | `1.0` | `exposure_time` 을 줄 때만 |

노드는 자기 상태를 1초마다 `diagnostics` 로 낸다: connected, camera (센서, 크기, 센서 모드), camera_fps, compressed_rate · raw_rate (Hz, 끄면 `off`), dropped_frames, late_frames, exposure_ms, analogue_gain, image_age (s).

`PicamNode` 에는 상태가 있다 ([lifecycle](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/lifecycle_KO.md)): 영상이 처음 오면 `active`, 연결이 없는 동안 `inactive`, 다시 오면 다시 `active` 다. `picam/change_state` 에 `deactivate` 를 주면 카메라를 연 채 토픽을 모두 멈추고, `cleanup` 은 카메라를 닫는다. 사람이 끈 노드는 사람이 켤 때까지 꺼져 있다. 앱이 할 일은 없다.

노드는 **TF 를 내지 않는다**: `camera_optical_frame` 의 자리는 로봇의 URDF 가 정한다.

| CMake 옵션 | 기본값 | 의미 |
|---|---|---|
| `PICAM_SRF_BUILD_HARDWARE` | `ON` | pkg-config 로 libcamera (0.2 이상) 를 찾으면 `picam_srf::hardware` 를 빌드 |
| `PICAM_SRF_BUILD_TESTS` | 최상위 프로젝트일 때 `ON` | 단위 테스트 빌드 |

### 왜 640×480, 15 fps 인가

- 640×480 은 TurtleBot3 가 이 카메라를 켜는 크기이고, 15 fps 와 JPEG 품질 70 은 realsense-srf 의 기본값이다: 한 로봇의 두 카메라가 비슷하게 움직인다.
- 크기 조절과 색 변환은 영상 처리기가 한다. CPU 에 남는 일은 libjpeg 로 한 코어에서 하는 JPEG 인코딩이다. **잰 값이 아니라 어림이다:** 라즈베리파이 4 라면 1초에 15장에 네 코어의 몇 % 쯤일 것이다 (PC 에서 한 장에 약 1 ms, 라즈베리파이 4 의 코어는 5 ~ 10배 느리다고 보았다). 올리기 전에 자기 것에서 `top` 을 봐야 한다.
- 하드웨어 인코더는 쓰지 않는다. 라즈베리파이 4 에는 있지만 라즈베리파이 5 는 [영상을 소프트웨어로 인코딩](https://www.raspberrypi.com/documentation/computers/camera_software.html#rpicam-vid)하므로, 이 방식이면 둘에서 똑같이 된다.

### 토픽 켜고 끄기

토픽 하나하나를 노드가 도는 동안 표준 파라미터 서비스 `<node>/set_parameters` 로 켜고 끌 수 있다. 끈 것은 인코딩하지 않고, 둘 다 끄면 복사도 하지 않는다. 카메라는 계속 돌므로 다시 켜면 노출이 맞은 채로 바로 나오고, 끈 것을 고장으로 알리지 않는다. 다른 srf 드라이버처럼, 켠 토픽은 듣는 곳이 없어도 인코딩한다.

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

libcamera 는 프레임마다 그 프레임이 시작한 때를 켜진 뒤로 센 시간으로 찍는다. 노드는 프레임마다 두 시계를 함께 읽어 그 순간을 시스템 시각으로 옮긴다. 그래서 네트워크로 시계를 맞춘 뒤에도 바로 맞는다. 프레임의 시작, 곧 첫 줄의 시각이며 그림 가운데의 시각이 아니다. 0.5초보다 오래된 영상은 버린다.

### SLAM 에 쓸 때

- **롤링 셔터.** Global Shutter Camera 말고는 모두 그림을 한 줄씩 읽는다. Camera Module 2 는 위에서 아래까지 길게는 24 ms (1 / 41 fps) 이다. 로봇이 도는 동안 세로선이 기운다: 1 rad/s 로 돌면 1.4° 까지, 640 화소에서 14 화소다. 천천히 돌거나 Global Shutter Camera 를 써야 한다.
- **자동 노출** 은 프레임 하나만큼 (15 fps 면 67 ms) 길어질 수 있어 실내에서 움직이면 그림이 번지고, 영상마다 밝기도 달라진다. `fps` 를 30 으로 하면 반으로 줄고, `exposure_time` 으로 고정할 수도 있다.
- Camera Module 3 의 렌즈는 움직이지 않는다: libcamera 가 놓은 자리에 둔다. 초점을 맞추면 카메라의 기하가 바뀌기 때문이다.
- `CameraInfo` 가 없으므로 쓰는 쪽이 렌즈를 알아야 한다. 예를 들어 위의 화각으로.

## 뷰어 플러그인

![웹 뷰어의 Picam 탭: 시뮬레이션 카메라 그림, 초당 장수 · 영상 나이 · 한 장 크기 그래프, 상태 패널](docs/images/picam-view.jpg)

*시뮬레이션 카메라를 붙인 웹 플러그인 (multi-control-ws 시뮬레이터, 640×480 · 30 fps).*

[srf-viz](https://github.com/dooboostore-robotics/srf-viz) 뷰어용 선택 플러그인이다. 토픽과 파라미터 서비스만 쓰고 장치에는 손대지 않으므로, 다른 머신의 뷰어에서도 동작한다. 3초 동안 아무것도 오지 않으면 "no data" 로 표시한다.

- **메인 탭** (웹, Qt) — 실시간 영상이다. 탭이 보이는 동안만 받는다. JPEG 토픽을 보고, 원본만 켜 두었으면 원본을 본다. 옆에는 최근 10 · 30 · 60 초의 그래프가 있다 (멈춤 단추): 찍은 · 보낸 · 받은 초당 장수, 영상의 나이, 한 장 크기, 그리고 카메라가 알려 주면 노출. 영상이 없으면 왜 없는지와 할 일을 알려 준다.
- **오른쪽 패널** (웹, Qt) — 상태: 레벨과 메시지, 카메라와 fps, 토픽마다 초당 장수, 빠진 장, 노출, 영상의 나이. 그 아래 설정: 읽을 토픽 (로봇이 내는 것 가운데 고르거나 직접 적는다. 다음에도 남는다), `jpeg_quality`, 토픽마다 켜고 끄는 스위치 (노드의 `enable_*` 파라미터).
- **터미널** — 같은 상태와 스위치가 있는 화면 하나. 영상과 그래프는 없다.

| 뷰어 | 라이브러리 (`viz/`) | 뷰어 main 에서 등록 | Plugin id |
|---|---|---|---|
| Qt | `picam_srf::viz_qt` (`viz/qt/picam_srf_qt_plugin.hpp`) | `picam_srf::viz::register_qt_plugin(registry);` | `picam` (탭과 dock "Picam") |
| 터미널 | `picam_srf::viz_tui` (`viz/tui/picam_plugin.hpp`) | `registry.add("picam", [] { return std::make_unique<picam_srf::viz::PicamTuiPlugin>(); });` | `picam` (메인 메뉴 → "Picam" 화면) |
| 웹 | `picam_srf::viz_web` (`viz/web/picam_srf_web_plugin.hpp`) | `picam_srf::viz::register_web_plugin(registry);` | `picam` (탭과 panel "Picam") |

각 `register_*_plugin` 과 `PicamTuiPlugin` 은 이름 둘을 선택 인자로 받는다: 노드의 `diagnostics_name` (기본값 `"Picam"`) 과 스위치가 쓸 노드 이름 (기본값 `"picam"`)이다.

Qt 와 웹은 처음에 읽을 JPEG 토픽 (기본값 `"camera/image_raw/compressed"`. 원본은 여기서 `/compressed` 를 뺀 것) 도 받는다. 사용자가 패널에서 고른 것이 이긴다. [realsense-srf](https://github.com/dooboostore-robotics/realsense-srf) 웹 플러그인의 **RealSense Camera** 탭도 같은 영상을 보여 줄 수 있다: `.color_topic = "camera/image_raw/compressed"` 를 준다.

각 라이브러리는 해당 srf-viz target (`srf_viz::qt`, `srf_viz::tui`, `srf_viz::web`) 이 있을 때만 빌드된다. 앱 뷰어가 직접 `viz/` 를 추가한다 — 여러 번 추가해도 안전하다:

```cmake
add_subdirectory(<path>/picam-srf/viz ${CMAKE_CURRENT_BINARY_DIR}/picam_srf_viz)
target_link_libraries(my_viz_web PRIVATE picam_srf::viz_web)   # 또는 picam_srf::viz_qt · picam_srf::viz_tui
```

이 저장소의 `CMakeLists.txt` 도 마지막에 `add_subdirectory(viz)` 가 있어서, srf-viz 가 드라이버보다 먼저 추가돼 있으면 플러그인을 빌드한다.

## 시뮬레이터

`simulator/` 에 [srf-simulator](https://github.com/dooboostore-robotics/srf-simulator) 용 카메라가 있다: `picam_srf::simulator::SimulatedPicamHardware` 이 `PicamBaseHardware` 를 구현하므로 똑같은 `PicamNode` 가 시뮬레이션 시각으로 그 위에서 돈다.

```cmake
add_subdirectory(<path>/picam-srf/simulator ${CMAKE_CURRENT_BINARY_DIR}/picam_srf_simulator)  # srf-simulator 뒤에
target_link_libraries(my_simulator PRIVATE picam_srf::simulator)
```

```cpp
#include "picam_srf/nodes/picam_node.hpp"
#include "picam_srf/simulator/hardware/simulated_picam_hardware.hpp"

picam_srf::simulator::SimulatedPicamOptions options;
options.module = picam_srf::simulator::Module::v2();
options.urdf_path = "robot.urdf";  // camera_optical_frame 링크가 있어야 합니다. 이름이 다르면 options.link
picam_srf::simulator::SimulatedPicamHardware sim_camera(options);  // simulator.add_plugin(...) 으로 붙이거나, CameraMount 에 attach()
picam_srf::PicamNode camera(context, sim_camera);
context.devices().start();
```

| 모듈 | 센서 전체의 가로 화각 | 출처 |
|---|---|---|
| `Module::v1()` | 53.50° | Module 1 이 단종되기 전의 라즈베리파이 하드웨어 사양 ([그때 문서](https://github.com/raspberrypi/documentation/blob/30e5e9f237dda1363499f56073c54468524dfdf7/documentation/asciidoc/accessories/camera/camera_hardware.adoc)) |
| `Module::v2()` | 62.2° | [하드웨어 사양](https://www.raspberrypi.com/documentation/accessories/camera.html#hardware-specification) |
| `Module::v3()` | 66° | 같은 곳 |
| `Module::v3_wide()` | 102° | 같은 곳 |
| `Module::hq(focal_length_mm)` | 2 · atan(너비 / 2 / 초점거리), 6 mm 면 55° | 같은 곳의 센서 너비 6.287 mm |

공개된 각도이고, 실물을 보정한 값이 아니다. 세로 화각은 센서 모양에서 나오며 공개된 값과 1° 안으로 맞는다 (Module 3 Wide 는 3°: 렌즈가 핀홀이 아니기 때문). 프레임 속도는 로봇의 `CameraMount` 가 부르는 주기다.

| 효과 | 흉내 |
|---|---|
| 화각, 영상 비율 때문에 잘리는 옆 | 냄 |
| 화소 잡음, 어두운 모서리 | 냄. 렌더러의 것이고 세기는 시뮬 RealSense 와 같다. 라즈베리파이 카메라로 잰 값이 아니다 |
| 움직임 번짐, 자동 노출 | 안 냄. realsense-srf 의 시뮬 카메라에 둘 다 있지만 그 클래스 안에 있다. srf-simulator 로 옮겨 두 카메라가 같이 쓰는 것이 맞다 |
| 롤링 셔터 | 안 냄. 첫 줄에서 끝 줄까지의 시간은 위쪽 한계만 알고 (Module 2 는 24 ms, Module 3 은 18 ms: 그 모드의 가장 빠른 속도로 한 프레임) 잰 값이 없으며, srf 에서 이 카메라로 SLAM 을 하는 곳이 아직 없다. 진짜 로봇은 도는 동안 시뮬보다 나쁘다 |
| 렌즈 왜곡 | 안 냄. Module 3 Wide 에서 가장 크다 |

## 확인한 것

| | |
|---|---|
| 카메라 대역으로 돌려 봄 | 노드, 뷰어 플러그인, 시뮬 카메라 |
| PC 에서 libcamera 0.7.0 의 *가상* 카메라로 돌려 봄 | `PicamHardware` 의 열기, 받기, 멈추기, 다시 붙기, 한 프로그램에서 카메라 둘, 시각. 화소 형식은 바꿔서 했다 (가상 카메라에는 RGB 가 없음) |
| 컴파일만 | `PicamHardware` 그대로, libcamera 0.2.0 (Ubuntu 24.04) 과 0.7.0 (Ubuntu 26.04), x86-64 |
| 문서로만 | 진짜 라즈베리파이에 관한 모든 것: 센서 모드, 색 (빨강과 파랑이 바뀌지 않는지), 노출, CPU, 카메라 둘을 같이 쓰기 |

## 잰 값

아직 재지 않은 것: 라즈베리파이에서의 CPU, 늦음, 실제로 나오는 프레임 주기.

## 디렉터리 구조

```
include/picam_srf/  hardware/picam_base_hardware.hpp  hardware/picam_hardware.hpp  devices/sensor/picam_sensor.hpp  frame_encode.hpp  capture_math.hpp  nodes/picam_node.hpp
src/                같은 짜임
tests/              test_capture_math.cpp  test_frame_encode.cpp  test_picam_node.cpp  fake_picam.hpp  test_images.hpp
simulator/                srf-simulator 용 시뮬 카메라 — "시뮬레이터" 참고
docs/               architecture.md
viz/                뷰어 플러그인: core/ qt/ tui/ web/ tests/ — "뷰어 플러그인" 참고
```

## 라이선스

MIT — [LICENSE](LICENSE) 참고.
