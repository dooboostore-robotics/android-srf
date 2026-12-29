English · [한국어](architecture_KO.md)

# Architecture

> **Summary**: One node with a WebSocket connection for the IMU, and a second one for the GPS while it is enabled. Each connection has its own thread, which reads, joins and publishes; a timer reports the health once a second. How to use it is in the [README](../README.md), the app's messages are in [messages](messages.md).

## Parts

```mermaid
flowchart LR
    A["app"] -->|"/sensors/connect"| S["WebSocketClient"]
    A -->|"/gps"| G["WebSocketClient"]
    subgraph N["SensorServerNode"]
        S --> P["parse"] --> J["ImuAssembler<br/>three sensors → one Imu"]
        G --> Q["parse_gps"]
        H["health timer"]
    end
    J -->|imu/data| T["topics"]
    Q -->|gps/fix| T
    H -->|diagnostics| T
```

| Part | Code | What it does |
|---|---|---|
| node | `nodes/sensor_server/sensor_server_node.*` | Parameters, both connections, topics, health |
| parser | `nodes/sensor_server/sensor_server_protocol.*` | Pure functions: one JSON message in, one checked reading out |
| joining | `nodes/sensor_server/imu_assembler.*` | One `Imu` per gyroscope reading; the others are interpolated to its time |
| connection | `web_socket_client.*` | Any app: handshake, frames, pings, tries again a second after the connection ended |
| clock | `clock_offset.*` | Any app: phone time → local time. One for the gyroscope, one for the GPS |
| simulated phone | `simulator/` | Speaks the same messages from a server on this computer |
| viewers | `viz/` | Web, Qt and terminal plugins; only topics and the parameter service |

## Threads

- **IMU thread**: connects, reads, joins and publishes `imu/data`. It stays connected while `enable_imu` is off and throws the messages away.
- **GPS thread**: the same for `gps/fix`. It exists only while `enable_gps` is on, because the app runs the phone's GPS for this connection.
- **Node's strand**: the health timer.
- **Parameters**: a change runs on the thread that called the service. Switching the GPS off waits until its thread has ended.

Both threads wake at least every 0.1 s to see whether they should stop. One mutex guards the counters. The destructor shuts the node down first, so the closing connections are not reported as a fault.

## Flow

```mermaid
sequenceDiagram
    participant A as app on the phone
    participant I as IMU thread
    participant T as topics
    loop every second until it works
        I->>A: connect, ask for the three sensors
        A-->>I: accepted, or refused, or no answer in 3 s
    end
    opt the phone lacks a sensor
        A-->>I: close 4001
        I->>A: 1 s later: again, without the rotation vector
    end
    loop while the server runs
        A->>I: acceleration, orientation: kept
        A->>I: gyroscope: waits for the others
        A->>I: acceleration, orientation after it
        I->>T: imu/data at the gyroscope's time
        Note over I,T: a value not there within 0.1 s is marked with -1
    end
    opt 1 s without a byte
        I->>A: ping
    end
    Note over A,I: STOP in the app, cable out, or 3 s without a byte
    I->>A: again from the start, 1 s later
```

The stamp: the gyroscope message that came fastest gives the offset between the two clocks. It may creep up by 0.1 ms per second, and a jump of 1 s or more starts over.

If the app closes with 4001 again without the rotation vector, the node goes back and forth between the two requests: this phone lacks the gyroscope or the accelerometer.

The node itself is a `LifecycleNode`: `active` from the first data of the phone on a connection, `inactive` while there is no connection, and `inactive` for as long as a person switched it off. A connection that falls silent stays `active`; `diagnostics` warns.

## Messages

What the app sends: [messages](messages.md). This repository defines no srf message: it publishes `Imu`, `NavSatFix` and `DiagnosticArray` of [srf-engine](https://github.com/dooboostore-robotics/srf-engine), which have the fields of the ROS 2 messages.
