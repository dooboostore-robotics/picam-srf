English · [한국어](architecture_KO.md)

# Architecture

> **Summary**: `PicamNode` opens one Raspberry Pi camera, on a thread of its own, and opens it again when no frame comes for 3 s. Its `PicamSensor` takes the newest frame in the sensor loop of the app, encodes and publishes it. Topics and parameters are in the [README](../README.md).

## Parts

```mermaid
flowchart LR
    CAM["camera module"] --> LC["libcamera"]
    LC --> DEV
    SIM["SimulatedPicamHardware"] -.-> RUN
    subgraph DEVB["PicamHardware"]
        DEV["newest frame,<br/>time of the sensor"]
    end
    subgraph N["PicamNode"]
        RUN["PicamSensor<br/>sensor loop"] --> ENC["encode JPEG"]
        OPEN["camera thread"]
        TIM["diagnostics<br/>timer"]
    end
    OPEN -- "open, close" --> DEV
    DEV --> RUN
    ENC --> OUT["image topics"]
    TIM --> DIA["diagnostics"]
```

| Part | Code | What it does |
|---|---|---|
| node | `PicamNode` | Parameters, the camera thread, `diagnostics` |
| sensor | `PicamSensor` | Takes an image, encodes and publishes it. One lock for taking, opening and closing |
| interface | `PicamBaseHardware` | What the node talks to: `connect`, `wait_image`, `stats` |
| device | `PicamHardware` | libcamera: chooses the sensor mode, sets the frame rate and exposure, maps the image memory |
| stand-in | `picam_srf::simulator::SimulatedPicamHardware` | The same interface, drawn by srf-simulator |
| helpers | `capture_math.hpp`, `frame_encode.hpp` | Sensor mode with the whole picture, sensor time → system time, JPEG |

## Threads

| Thread | Runs | Notes |
|---|---|---|
| camera thread | `PicamNode::run` | One per node. Opens the camera, looks 20 times a second whether frames come, and opens it again when none do. `cleanup` ends and joins it first. Not in the sensor loop, because opening takes long and the lidar and the IMU are read there |
| sensor loop | `PicamSensor::read` | One for all sensors of the app (`context.devices()`), every `period`. Encodes and publishes a new frame and never waits for one |
| libcamera's own | `PicamHardware::Impl::completed`, `lost` | Keeps the newest frame and gives the one before back to the camera; nothing is copied here |
| node callbacks | the strand of the node | The diagnostics timer and parameter changes |
| drawing | `SimulatedPicamHardware::draw` | Only with the simulated camera |

All `PicamHardware`s of a program share one libcamera `CameraManager`: libcamera allows only one.

## Flow

A frame, a late frame and a camera that stops:

```mermaid
sequenceDiagram
    participant C as libcamera
    participant D as PicamHardware
    participant N as PicamNode
    participant S as PicamSensor
    participant V as viewer
    N->>D: connect()
    D->>C: open, sensor mode, start
    loop every frame
        C->>D: frame with the sensor's time
        Note over D: keeps only the newest
        S->>D: wait_image(0)
        D->>S: copy of the frame
        alt older than 0.5 s
            Note over S: dropped, late_frames + 1
        else
            S->>V: JPEG and/or rgb8, that time
        end
    end
    C--xD: no more frames
    N->>V: diagnostics after data_timeout (1 s):<br/>the camera sends no images
    Note over N: 3 s without a frame
    N->>D: disconnect()
    loop every 3 s until it opens
        N->>D: connect()
        N->>V: diagnostics: what is wrong
    end
```

- With both topics off no frame is copied, but the camera keeps running, and a camera that stops is still noticed.
- A frame that cannot be encoded is left out without a message.
- The stamp is the start of the frame, moved from the computer's monotonic clock to system time for each frame.

The node itself is a `LifecycleNode`: `active` from the first image on a connection, `inactive` while there is no connection, and `inactive` for as long as a person switched it off. A camera that sends nothing any more is opened again, and is `inactive` until an image comes.

`diagnostics` is worked out anew each time from whether the camera is open, the last reason it was not, and the age of the last frame.

| Level | Message |
|---|---|
| 0 ok | `ok`, or `connected, everything is off` |
| 1 warning | `the camera sends no images - …`, `images older than 0.5 s are dropped (late_frames) - …` |
| 2 error | `opening the camera`, or the reason it does not open (the table in the [README](../README.md#8-troubleshooting)) |

## Messages

This repository defines no message. It uses `sensor_msgs/Image`, `diagnostic_msgs/DiagnosticArray` and the `rcl_interfaces` parameter services of [srf-engine](https://github.com/dooboostore-robotics/srf-engine) (`srf_engine/msgs.hpp`), which have the fields of the ROS 2 messages. The JPEG goes out as an `Image` with encoding `jpeg` and `step` 0, not as a `CompressedImage`.
