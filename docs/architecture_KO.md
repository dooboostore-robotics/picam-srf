[English](architecture.md) · 한국어

# 구조

> **요약**: `PicamNode` 는 라즈베리파이 카메라 하나를 자기 스레드에서 열고, 3 초 동안 프레임이 안 오면 다시 연다. 그 안의 `PicamSensor` 가 앱의 센서 루프에서 가장 새 프레임을 가져와 인코딩해서 낸다. 토픽과 파라미터는 [README](../README_KO.md) 에 있다.

## 부분

```mermaid
flowchart LR
    CAM["카메라 모듈"] --> LC["libcamera"]
    LC --> DEV
    SIM["SimulatedPicamHardware"] -.-> RUN
    subgraph DEVB["PicamHardware"]
        DEV["가장 새 프레임,<br/>센서의 시각"]
    end
    subgraph N["PicamNode"]
        RUN["PicamSensor<br/>센서 루프"] --> ENC["JPEG 인코딩"]
        OPEN["카메라 스레드"]
        TIM["진단<br/>타이머"]
    end
    OPEN -- "열기, 닫기" --> DEV
    DEV --> RUN
    ENC --> OUT["영상 토픽"]
    TIM --> DIA["diagnostics"]
```

| 부분 | 코드 | 하는 일 |
|---|---|---|
| 노드 | `PicamNode` | 파라미터, 카메라 스레드, `diagnostics` |
| 센서 | `PicamSensor` | 영상을 가져와 인코딩해서 낸다. 가져오기 · 열기 · 닫기를 잠금 하나로 막는다 |
| 인터페이스 | `PicamBaseHardware` | 노드가 말을 거는 상대: `connect`, `wait_image`, `stats` |
| 장치 | `PicamHardware` | libcamera: 센서 모드를 고르고, 프레임 속도와 노출을 정하고, 영상 메모리를 잇는다 |
| 대역 | `picam_srf::simulator::SimulatedPicamHardware` | 같은 인터페이스. srf-simulator 가 그린다 |
| 도움 함수 | `capture_math.hpp`, `frame_encode.hpp` | 화면이 잘리지 않는 센서 모드, 센서 시각 → 시스템 시각, JPEG |

## 스레드

| 스레드 | 도는 것 | 참고 |
|---|---|---|
| 카메라 스레드 | `PicamNode::run` | 노드마다 하나. 카메라를 열고, 1 초에 20 번 프레임이 오는지 보고, 안 오면 다시 연다. `cleanup` 이 가장 먼저 이 스레드를 끝내고 기다린다. 여는 데 오래 걸려서 라이다와 IMU 를 읽는 센서 루프에 넣지 않는다 |
| 센서 루프 | `PicamSensor::read` | 앱의 모든 센서에 하나 (`context.devices()`), `period` 마다. 새 프레임을 인코딩해서 내고, 프레임을 기다리지 않는다 |
| libcamera 의 것 | `PicamHardware::Impl::completed`, `lost` | 가장 새 프레임을 갖고, 앞의 것은 카메라에 돌려준다. 여기서는 아무것도 복사하지 않는다 |
| 노드 콜백 | 노드의 strand | 진단 타이머와 파라미터 바꾸기 |
| 그리기 | `SimulatedPicamHardware::draw` | 시뮬 카메라일 때만 |

한 프로그램의 `PicamHardware` 들은 libcamera `CameraManager` 하나를 같이 쓴다: libcamera 가 하나만 허락한다.

## 흐름

프레임 하나, 늦은 프레임, 그리고 멈춘 카메라:

```mermaid
sequenceDiagram
    participant C as libcamera
    participant D as PicamHardware
    participant N as PicamNode
    participant S as PicamSensor
    participant V as 뷰어
    N->>D: connect()
    D->>C: 열기, 센서 모드, 시작
    loop 프레임마다
        C->>D: 센서의 시각이 든 프레임
        Note over D: 가장 새것만 갖는다
        S->>D: wait_image(0)
        D->>S: 프레임의 사본
        alt 0.5 초보다 오래됨
            Note over S: 버린다, late_frames + 1
        else
            S->>V: JPEG 나 rgb8 (또는 둘 다), 그 시각으로
        end
    end
    C--xD: 프레임이 더 안 옴
    N->>V: data_timeout (1 초) 뒤 diagnostics:<br/>카메라가 영상을 안 보냄
    Note over N: 3 초 동안 프레임 없음
    N->>D: disconnect()
    loop 열릴 때까지 3 초마다
        N->>D: connect()
        N->>V: diagnostics: 무엇이 잘못됐나
    end
```

- 두 토픽이 다 꺼져 있으면 프레임을 복사하지 않지만 카메라는 계속 돈다. 카메라가 멈추면 그래도 알아챈다.
- 인코딩할 수 없는 프레임은 알림 없이 뺀다.
- 스탬프는 프레임이 시작된 때다. 프레임마다 컴퓨터의 monotonic 시계에서 시스템 시각으로 옮긴다.

노드는 `LifecycleNode` 다: 연결되어 영상이 처음 오면 `active`, 연결이 없으면 `inactive`, 사람이 끄면 켤 때까지 `inactive`. 영상을 안 보내게 된 카메라는 다시 열고, 영상이 올 때까지 `inactive` 다.

`diagnostics` 는 카메라가 열려 있는지, 마지막으로 못 연 까닭, 마지막 프레임의 나이로 매번 새로 정한다.

| Level | 글 |
|---|---|
| 0 정상 | `ok`, 또는 `connected, everything is off` (이어졌고 모두 꺼져 있음) |
| 1 경고 | `the camera sends no images - …` (카메라가 영상을 안 보냄), `images older than 0.5 s are dropped (late_frames) - …` (0.5 초보다 오래된 영상을 버림) |
| 2 오류 | `opening the camera` (카메라를 여는 중), 또는 안 열리는 까닭 ([README](../README_KO.md#8-문제-해결) 의 표) |

## 메시지

이 저장소는 메시지를 정의하지 않는다. [srf-engine](https://github.com/dooboostore-robotics/srf-engine) 의 `sensor_msgs/Image`, `diagnostic_msgs/DiagnosticArray`, `rcl_interfaces` 파라미터 서비스 (`srf_engine/msgs.hpp`) 를 쓰고, 필드는 ROS 2 메시지와 같다. JPEG 는 `CompressedImage` 가 아니라 인코딩이 `jpeg` 이고 `step` 이 0 인 `Image` 로 나간다.
