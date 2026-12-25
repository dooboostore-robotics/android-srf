English · [한국어](messages_KO.md)

# Messages of the app

> **Summary**: What the SensorServer app sends: JSON text over a WebSocket, one message per reading, on one connection for the sensors and one for the GPS. The parser is `sensor_server_protocol.hpp`, the connection `web_socket_client.cpp`. Only tried against a stand-in, not with a real phone.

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
    SensorReading "3 sensors" --> "1" Imu : enable_imu
    GpsReading --> NavSatFix : enable_gps
```

## Connection

| | Value |
|---|---|
| Sensors | `/sensors/connect?types=[…]`, percent-encoded: gyroscope, accelerometer and, unless the phone lacks it, rotation vector |
| GPS | `/gps` |
| Address | IPv4 only, no encryption, no password |
| Largest message | 64 KiB; the HTTP answer 8 KiB |
| Not text | binary messages are skipped |

The app closes a connection with a code:

| Code | Meaning | What the node does |
|---|---|---|
| 4001 | the phone has no such sensor | asks again without the rotation vector (or with it, if it was left out) |
| 4004 | the server was stopped | tries again every second |
| other | shown with the app's text | tries again every second |

When the node ends it closes with 1001.

## Sensor reading → `sensor_msgs/Imu`

| Name | Type | Unit | Meaning |
|---|---|---|---|
| `type` | string | | `android.sensor.gyroscope`, `android.sensor.accelerometer` or `android.sensor.rotation_vector` |
| `timestamp` | integer | ns | since the phone started; must be above 0 |
| `values` | numbers | see below | at least 3, each within ±10⁶ |
| `accuracy` | integer | | not used |

| Sensor | `values` | Unit | Field of `Imu` |
|---|---|---|---|
| gyroscope | x y z | rad/s | `angular_velocity`; its time becomes `header.stamp` |
| accelerometer | x y z | m/s², with gravity | `linear_acceleration` |
| rotation vector | x y z (w) (heading error) | | `orientation`. Without w it is computed; the length must be 1 ± 0.01; the fifth value is not used |

A value that is missing at the gyroscope's time has -1 in the first element of its covariance; the other covariances are 0 (unknown).

## GPS reading → `sensor_msgs/NavSatFix`

| Name | Type | Unit | Meaning |
|---|---|---|---|
| `latitude` | number | ° | −90 … 90, else dropped |
| `longitude` | number | ° | −180 … 180, else dropped |
| `altitude` | number | m | above the ellipsoid; NaN when it is missing |
| `accuracy` | number | m | 68 % of the fixes are within it. σ = accuracy / 1.51; missing or 0 → covariance unknown |
| `verticalAccuracyMeters` | number | m | σ of the altitude; missing or 0 → twice the σ across |
| `elapsedRealtimeNanos` | integer | ns | since the phone started; missing or 0 → the arrival time is used |

Other fields of the message are not read. `status` is always `STATUS_FIX` with `SERVICE_GPS`, the covariance type `COVARIANCE_TYPE_APPROXIMATED` or `COVARIANCE_TYPE_UNKNOWN`.
