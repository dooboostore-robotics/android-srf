[English](messages.md) · 한국어

# 앱의 메시지

> **요약**: SensorServer 앱이 보내는 것: WebSocket 으로 오는 JSON 글, 값 하나에 메시지 하나, 센서용 연결 하나와 GPS 용 연결 하나. 파서는 `sensor_server_protocol.hpp`, 연결은 `web_socket_client.cpp` 다. 진짜 폰이 아니라 대역으로만 시험했다.

```mermaid
classDiagram
    class SensorReading {
        type
        timestamp
        values
        accuracy
    }
    class GpsReading {
        latitude, longitude, altitude
        accuracy, verticalAccuracyMeters
        elapsedRealtimeNanos
    }
    SensorReading "센서 3 개" --> "1" Imu : enable_imu
    GpsReading --> NavSatFix : enable_gps
```

## 연결

| | 값 |
|---|---|
| 센서 | `/sensors/connect?types=[…]`, percent 인코딩: 자이로, 가속도계, 그리고 폰에 있으면 회전 벡터 |
| GPS | `/gps` |
| 주소 | IPv4 만, 암호화 없음, 비밀번호 없음 |
| 가장 큰 메시지 | 64 KiB. HTTP 답은 8 KiB |
| 글이 아닌 것 | 바이너리 메시지는 건너뛴다 |

앱은 코드와 함께 연결을 닫는다:

| 코드 | 뜻 | 노드가 하는 일 |
|---|---|---|
| 4001 | 폰에 그 센서가 없다 | 회전 벡터를 빼고 다시 부탁한다 (이미 뺐으면 넣고) |
| 4004 | 서버를 멈췄다 | 1 초마다 다시 해 본다 |
| 그 밖 | 앱의 글과 함께 보여 준다 | 1 초마다 다시 해 본다 |

노드가 끝날 때는 1001 로 닫는다.

## 센서 값 → `sensor_msgs/Imu`

| 이름 | 타입 | 단위 | 뜻 |
|---|---|---|---|
| `type` | string | | `android.sensor.gyroscope`, `android.sensor.accelerometer`, 또는 `android.sensor.rotation_vector` |
| `timestamp` | integer | ns | 폰을 켠 뒤로. 0 보다 커야 한다 |
| `values` | 숫자들 | 아래를 보라 | 3 개 이상, 저마다 ±10⁶ 안 |
| `accuracy` | integer | | 안 쓴다 |

| 센서 | `values` | 단위 | `Imu` 의 필드 |
|---|---|---|---|
| 자이로 | x y z | rad/s | `angular_velocity`. 그 시각이 `header.stamp` 가 된다 |
| 가속도계 | x y z | m/s², 중력 포함 | `linear_acceleration` |
| 회전 벡터 | x y z (w) (방향 오차) | | `orientation`. w 가 없으면 셈한다. 길이는 1 ± 0.01 이어야 한다. 다섯째 값은 안 쓴다 |

자이로 시각에 없는 값은 공분산의 첫 칸이 -1 이다. 나머지 공분산은 0 (모름) 이다.

## GPS 값 → `sensor_msgs/NavSatFix`

| 이름 | 타입 | 단위 | 뜻 |
|---|---|---|---|
| `latitude` | number | ° | −90 … 90, 아니면 버린다 |
| `longitude` | number | ° | −180 … 180, 아니면 버린다 |
| `altitude` | number | m | 타원체 위의 높이. 없으면 NaN |
| `accuracy` | number | m | 잰 자리의 68 % 가 이 안에 든다. σ = accuracy / 1.51. 없거나 0 이면 → 공분산 모름 |
| `verticalAccuracyMeters` | number | m | 고도의 σ. 없거나 0 이면 → 수평 σ 의 두 배 |
| `elapsedRealtimeNanos` | integer | ns | 폰을 켠 뒤로. 없거나 0 이면 → 도착한 시각을 쓴다 |

메시지의 다른 칸은 읽지 않는다. `status` 는 늘 `STATUS_FIX` 이고 `SERVICE_GPS` 다. 공분산 종류는 `COVARIANCE_TYPE_APPROXIMATED` 나 `COVARIANCE_TYPE_UNKNOWN` 이다.
