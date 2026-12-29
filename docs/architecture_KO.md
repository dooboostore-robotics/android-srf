[English](architecture.md) · 한국어

# 구조

> **요약**: 노드 하나에 IMU 용 WebSocket 연결 하나, 그리고 GPS 를 켠 동안 GPS 용으로 하나 더. 연결마다 읽고 묶고 내는 자기 스레드가 있고, 타이머가 1 초에 한 번 상태를 알린다. 쓰는 법은 [README](../README_KO.md), 앱의 메시지는 [메시지](messages_KO.md) 에 있다.

## 부분

```mermaid
flowchart LR
    A["앱"] -->|"/sensors/connect"| S["WebSocketClient"]
    A -->|"/gps"| G["WebSocketClient"]
    subgraph N["SensorServerNode"]
        S --> P["parse"] --> J["ImuAssembler<br/>센서 셋 → Imu 하나"]
        G --> Q["parse_gps"]
        H["상태 타이머"]
    end
    J -->|imu/data| T["토픽"]
    Q -->|gps/fix| T
    H -->|diagnostics| T
```

| 부분 | 코드 | 하는 일 |
|---|---|---|
| 노드 | `nodes/sensor_server/sensor_server_node.*` | 파라미터, 두 연결, 토픽, 상태 |
| 파서 | `nodes/sensor_server/sensor_server_protocol.*` | 순수 함수: JSON 메시지 하나가 들어가면 확인된 값 하나가 나온다 |
| 묶기 | `nodes/sensor_server/imu_assembler.*` | 자이로 값마다 `Imu` 하나. 나머지는 그 시각으로 보간한다 |
| 연결 | `web_socket_client.*` | 어느 앱에나: 핸드셰이크, 프레임, ping. 연결이 끝나면 1 초 뒤에 다시 해 본다 |
| 시계 | `clock_offset.*` | 어느 앱에나: 폰 시각 → 이 컴퓨터 시각. 자이로에 하나, GPS 에 하나 |
| 시뮬 폰 | `simulator/` | 이 컴퓨터의 서버에서 같은 메시지를 말한다 |
| 뷰어 | `viz/` | 웹 · Qt · 터미널 플러그인. 토픽과 파라미터 서비스만 쓴다 |

## 스레드

- **IMU 스레드**: 잇고, 읽고, 묶어서 `imu/data` 를 낸다. `enable_imu` 가 꺼져 있어도 이어 둔 채 메시지를 버린다.
- **GPS 스레드**: `gps/fix` 에 대해 같은 일을 한다. `enable_gps` 가 켜진 동안에만 있다. 앱이 이 연결 때문에 폰의 GPS 를 돌리기 때문이다.
- **노드의 strand**: 상태 타이머.
- **파라미터**: 바꾸는 일은 서비스를 부른 스레드에서 돈다. GPS 를 끄면 그 스레드가 끝날 때까지 기다린다.

두 스레드는 멈춰야 하는지 보려고 적어도 0.1 초마다 깬다. 셈 값은 mutex 하나가 지킨다. 소멸자는 노드를 먼저 닫으므로, 끊기는 연결을 고장으로 알리지 않는다.

## 흐름

```mermaid
sequenceDiagram
    participant A as 폰의 앱
    participant I as IMU 스레드
    participant T as 토픽
    loop 될 때까지 1 초마다
        I->>A: 잇기, 센서 셋을 달라고 하기
        A-->>I: 받아들임, 거절, 또는 3 초 동안 답 없음
    end
    opt 폰에 없는 센서가 있음
        A-->>I: 4001 로 닫음
        I->>A: 1 초 뒤 다시, 회전 벡터는 빼고
    end
    loop 서버가 도는 동안
        A->>I: 가속도, 자세: 갖고 있는다
        A->>I: 자이로: 나머지를 기다린다
        A->>I: 그 뒤의 가속도, 자세
        I->>T: 자이로 시각의 imu/data
        Note over I,T: 0.1 초 안에 안 온 값은 -1 로 표시한다
    end
    opt 1 초 동안 바이트 없음
        I->>A: ping
    end
    Note over A,I: 앱에서 STOP, 케이블이 빠짐, 또는 3 초 동안 바이트 없음
    I->>A: 1 초 뒤 처음부터 다시
```

스탬프: 가장 빨리 온 자이로 메시지가 두 시계의 차이를 정한다. 이 차이는 1 초에 0.1 ms 까지 천천히 늘 수 있고, 1 초 이상 튀면 처음부터 다시 잰다.

회전 벡터를 빼고도 앱이 또 4001 로 닫으면 노드는 두 요청을 번갈아 한다: 이 폰에는 자이로나 가속도계가 없는 것이다.

노드는 `LifecycleNode` 다: 연결되어 휴대폰의 데이터가 처음 오면 `active`, 연결이 없으면 `inactive`, 사람이 끄면 켤 때까지 `inactive`. 연결은 있는데 조용해지면 `active` 그대로이고 `diagnostics` 가 경고한다.

## 메시지

앱이 보내는 것: [메시지](messages_KO.md). 이 저장소는 srf 메시지를 정의하지 않는다: [srf-engine](https://github.com/dooboostore-robotics/srf-engine) 의 `Imu`, `NavSatFix`, `DiagnosticArray` 를 내고, 필드는 ROS 2 메시지와 같다.
