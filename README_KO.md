[English](README.md) · 한국어

# android-srf

ROS 2 스타일의 C++ 로보틱스 프레임워크 [srf](https://github.com/dooboostore-robotics/srf) 용 안드로이드 폰 드라이버입니다. 폰에서 센서 앱을 켜고 USB 케이블이나 와이파이로 이으면 자이로 · 가속도 · 방향이 `imu/data` 로 들어옵니다. ROS 2 도, 직접 만든 앱도 필요 없습니다.

## 지원 앱

| 앱 | 만든 사람 | 받는 곳 | Node | 상태 |
|---|---|---|---|---|
| **SensorServer** | Umer Farooq | [F-Droid](https://f-droid.org/packages/github.umer0586.sensorserver/) · [GitHub](https://github.com/umer0586/SensorServer) (무료, GPL-3.0, Android 6.0 이상) | `android_srf::SensorServerNode` | 폰을 대신하는 가짜로는 됩니다. **진짜 안드로이드 폰으로는 아직 확인하지 않았습니다.** |

로봇에서 필요한 계층을 모두 담고 있습니다:

| 계층 | 클래스 | 하는 일 |
|---|---|---|
| **Node** | `android_srf::SensorServerNode` | **직접 만드는 건 이것 하나뿐입니다.** 앱의 메시지를 읽어 `imu/data` 와 자기 상태를 publish 합니다. srf parameter 로 설정합니다. |
| 메시지 파서 | `android_srf::sensor_server` | 순수 함수 (네트워크 없음): JSON 메시지 하나를 넣으면 검사한 측정값 하나가 나옵니다. 단위 테스트가 있습니다. |
| 묶기 | `android_srf::sensor_server::ImuAssembler` | 순수 계산: 시각이 저마다 다른 센서 셋의 측정값을 `Imu` 메시지 하나로 묶습니다. 단위 테스트가 있습니다. |
| 연결 | `android_srf::WebSocketClient` | 앱과 상관없음: 자기 스레드에서 도는 작은 WebSocket 클라이언트. 끊기면 다시 붙고, 무엇이 빠졌는지 말로 알려 줍니다. |
| 시계 | `android_srf::ClockOffset` | 앱과 상관없음: 폰의 시각을 이 컴퓨터의 시계로 옮깁니다. 단위 테스트가 있습니다. |

## 폰에서 할 일

1. 앱을 설치하고 **Settings** 를 엽니다.
2. **Sampling Rate** 를 `5000` 으로 바꿉니다. 측정 사이의 시간을 마이크로초로 적는 칸이라 5000 이 200 Hz 입니다. **처음 값은 200000, 곧 5 Hz 뿐입니다.** 0 (폰이 낼 수 있는 만큼 빠르게) ~ 200000 을 넣을 수 있습니다. 안드로이드는 이 값을 희망으로만 받아들이므로, 실제 빠르기는 `imu_rate` 에서 보세요.
3. USB 케이블로 쓰면 **LocalHost** 를 켜고, 와이파이로 쓰면 꺼 둡니다.
4. 돌아가서 **START** 를 누릅니다. 설정은 이때 읽습니다: 바꾼 뒤에는 **STOP**, **START** 를 누르세요.
5. 둘 중 하나로 잇습니다:
   - **USB** (더 고르고, 남이 엿볼 수 없습니다): 폰에서 [USB 디버깅](https://developer.android.com/studio/debug/dev-options)을 켜고, 꽂은 뒤 화면의 물음을 허용하고, 컴퓨터에서 이것을 실행합니다 (`adb` 와 폰이 필요합니다):

     ```bash
     adb forward tcp:8080 tcp:8080
     ```

     폰을 뽑았다 꽂으면 다시 실행하세요. 앞의 포트가 이 컴퓨터의 것입니다. 8080 을 이미 쓰고 있으면 (srf 의 웹 뷰어가 자주 씁니다) `adb forward tcp:18080 tcp:8080` 처럼 바꾸고 node 의 `port` 를 18080 으로 합니다.
   - **와이파이**: 폰과 로봇이 같은 네트워크에 있어야 합니다. node 의 `host` 와 `port` 에 앱이 보여 주는 주소를 넣습니다. 앱에는 비밀번호도 암호화도 없어서, 그 네트워크에 있는 누구나 센서를 읽을 수 있습니다.

(앱 7.2.1 의 README 와 소스에서 확인한 것입니다. 이름은 버전마다 다를 수 있습니다.)

## Topic

| 데이터 | Topic (기본값) | 타입 | Frame | 빠르기 | 내는 때 |
|---|---|---|---|---|---|
| IMU: 자이로, 가속도, 방향 | `imu/data` | `Imu` | `imu_link` | 앱에서 정한 대로, 자이로 측정값 하나에 메시지 하나 | `enable_imu` (**기본으로 켜짐**) |
| GPS | `gps/fix` | `NavSatFix` | `gps` | 하늘이 트인 곳에서 1 Hz 쯤 | `enable_gps` (기본으로 꺼짐: 어디 있는지 드러납니다) |
| 자기장, 기압 | — | — | — | — | 지원 안 함: srf-engine 에 아직 `MagneticField`, `FluidPressure` 메시지가 없습니다 |

가짜 폰이 200 Hz 로 보낼 때 (센서마다 따로 오므로 1초에 메시지 600 개) 하나도 빠지지 않습니다.

### 센서 셋이 메시지 하나가 되는 법

앱은 센서마다 따로 보내고 측정값마다 시각이 다릅니다. node 는 **자이로 측정값 하나에, 그 시각으로** `Imu` 하나를 내고, 가속도와 방향은 그 시각의 값으로 보간합니다 (바로 앞과 바로 뒤 측정값 사이). 자이로가 기준인 까닭은 적분해서 쓰는 값이라 되풀이되거나 시각이 옮겨지면 안 되기 때문입니다. 마지막 값을 그냥 쓰지 않고 보간하면 빠르게 움직일 때도 맞습니다 (200 Hz 에서 마지막 값은 5 ms 까지 낡았습니다). 대신 다음 측정값을 기다리는데, 보통 한 주기입니다.

기다림은 길어야 0.1 초입니다. 자이로의 시각에서 0.1 초 안에 값이 없으면 그 값은 빼고, ROS 에서처럼 공분산의 첫 칸에 -1 을 적습니다. 다른 공분산은 모두 0 (모름) 입니다. 방향 (rotation vector) 센서가 없는 폰도 같습니다: 앱이 첫 연결을 거절하면 node 가 그 센서를 빼고 다시 요청하고 `orientation: none` 으로 알립니다.

## 시작하기

블록을 순서대로 복사해 실행하세요 — 폰은 없어도 됩니다. 3 ~ 6 단계와 7 단계의 CMake 프로젝트는 Ubuntu 24.04 (GCC 13, CMake 3.28) 에서 실행해 확인했습니다. macOS 는 아직 해 보지 않았습니다.

### 1. 준비물

CMake 3.25 이상, C++20 컴파일러, git, zlib · zstd (srf-engine 용). 드라이버 자체는 POSIX 소켓만 씁니다.

- **Ubuntu** — 패키지 `build-essential`, `cmake`, `git`, `zlib1g-dev`, `libzstd-dev`, 그리고 USB 로 이을 폰을 위한 `adb`.
- **macOS** — Xcode Command Line Tools, CMake, `zstd`, 그리고 `adb` 를 위한 [안드로이드 platform tools](https://developer.android.com/tools/releases/platform-tools).

### 2. 소스 받기

```bash
git clone https://github.com/dooboostore-robotics/android-srf.git && cd android-srf
```

### 3. 구성 (configure)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

이 드라이버는 [srf-engine](https://github.com/dooboostore-robotics/srf-engine) 이 필요합니다. 이 저장소 옆에 체크아웃이 있으면 (`../srf-engine`, 또는 `-DSRF_ENGINE_DIR=/path`) 그걸 쓰고, 없으면 첫 configure 때 GitHub 에서 받아오므로 (`-DSRF_ENGINE_GIT_TAG=main`) 네트워크 연결이 필요합니다.

### 4. 빌드

```bash
cmake --build build -j 4
```

### 5. 테스트

```bash
ctest --test-dir build --output-on-failure
```

`100% tests passed, 0 tests failed out of 1` 이 나와야 합니다 (`android_srf_tests`: WebSocket 클라이언트, 시계, 메시지 파서, 묶기, node).

### 6. 실행해 보기

```bash
SRF_TEST_FILTER=sensor_server_node ./build/android_srf_tests
```

`SensorServerNode` 를 가짜 폰 ([sim/include/android_srf/sim/fake_phone.hpp](sim/include/android_srf/sim/fake_phone.hpp), WebSocket 서버) 에 연결해 돌립니다. IMU 를 내는지, 200 Hz 에서 하나도 안 빠지는지, 도는 동안 꺼지고 켜지는지, GPS 는 켠 동안만 여는지, 끊기면 다시 붙는지, 방향 센서 없이도 되는지, 잘못된 것을 알려 주는지, 바로 끝나는지 확인합니다. `[ OK ] sensor_server_node_…` 열 줄과 잰 도착 간격, `all tests passed (10 ran)` 이 나와야 합니다. 폰이 있으면 [폰에서 할 일](#폰에서-할-일)을 따라 하고, [srf 프로젝트에서 사용하기](#srf-프로젝트에서-사용하기)에 나온 대로 node 를 만드세요.

### 7. 내 프로젝트에서 사용하기

CMake 의 FetchContent 를 쓰면 직접 clone 할 것이 없습니다 (프로젝트에 이미 `srf_engine::srf_engine` 이 있지 않으면 srf-engine 도 같이 받아 옵니다):

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_robot LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)

include(FetchContent)
FetchContent_Declare(android_srf GIT_REPOSITORY https://github.com/dooboostore-robotics/android-srf.git GIT_TAG main GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(android_srf)

add_executable(my_robot main.cpp)
target_link_libraries(my_robot PRIVATE android_srf::android_srf)
```

또는 srf-engine 옆에 git submodule 로 두고 engine 을 먼저 `add_subdirectory` 합니다 ([srf-examples](https://github.com/dooboostore-robotics/srf-examples) 가 쓰는 방식).

`GIT_TAG main` 은 최신 커밋을 따라갑니다. 늘 같은 빌드가 필요하면 커밋 해시로 고정하세요. node 를 만드는 코드는 다음 절에 있습니다.

### 8. 문제 해결

무엇이 잘못됐는지는 node 가 로그와 `diagnostics` (뷰어 패널) 에 적습니다:

| 문구 | 할 일 |
|---|---|
| `nothing listens on 127.0.0.1:8080 - plug the phone in and run: adb forward …` | 그 명령을 실행하세요. 폰을 뽑으면 풀립니다. `adb devices` 에 `unauthorized` 라고 나오면 폰 화면의 물음을 허용하세요. |
| `127.0.0.1:8080 took the connection and did not answer - …` | `adb forward` 는 됐지만 폰에서 듣는 앱이 없습니다: 앱을 열고 START 를 누르세요. **LocalHost** 가 켜져 있어야 하고, 앱의 포트가 `adb forward` 의 둘째 포트와 같아야 합니다. |
| `… refuses the connection - …` | 와이파이: 앱을 열어 START 를 누르고, `port` 를 앱이 보여 주는 것과 견주세요. |
| `no answer from … - …` | 와이파이: `host` 를 앱이 보여 주는 주소와 견주세요. 기기끼리 막아 둔 네트워크 (손님용, 회사) 에서는 케이블을 쓰세요. |
| `host must be an IPv4 address …` | `localhost` 같은 이름은 찾지 않습니다. |
| `what listens on … is not the app's server` | 다른 프로그램이 이 포트를 씁니다. 이 컴퓨터 쪽 포트를 바꾸세요: [폰에서 할 일](#폰에서-할-일). |
| `only 5 Hz - set Sampling Rate to 5000 …` | 50 Hz 보다 느리면 나옵니다. 단위는 마이크로초이고, 바꾼 뒤 STOP, START 를 누르세요. |
| `connected, but no … data - …` | 그 센서가 조용합니다. 앱에서 서버를 STOP, START 하세요. |
| `the app closed the connection (4001: …)` | 폰에 없는 센서가 있습니다. 방향 센서가 없으면 node 가 알아서 이어 가고, 자이로나 가속도가 없으면 그 폰은 쓸 수 없습니다. |
| `the app closed the connection (4004: Server stopped)` | START 를 누르세요. node 가 1초마다 다시 시도합니다. |
| `the app closed the connection or sent nothing for 3 s - …` | 앱이 돌고 있는지, 안드로이드가 배터리를 아끼려고 멈추지 않았는지 보세요. |
| `messages with an unexpected form are dropped (bad_messages)` | `no … data` 와 같이 나오면 폰이 아니라 srf 의 웹 뷰어가 이 포트 (8080) 를 쓰고 있는 것입니다. 이 컴퓨터 쪽 포트를 바꾸세요: [폰에서 할 일](#폰에서-할-일). 아니면 앱이 이 드라이버가 모르는 꼴로 보내는 것입니다. 앱 버전과 폰 기종을 적어 issue 를 열어 주세요. |
| `connected, everything is off` | 고장이 아닙니다: `enable_imu` 와 `enable_gps` 가 false 입니다. |
| `connected, but no gps - the app closed the connection (…)` | 폰 설정에서 앱의 위치 권한을 허락하세요. |
| `connected, but no gps fix - …` | 폰의 위치 기능을 켜고 밖으로 나가세요. 마지막 위치에서 11초 지나면 나옵니다. |

빌드:

- **`CMake 3.25 or higher is required`** — CMake 가 너무 오래됐습니다 (Ubuntu 22.04 기본은 3.22). [Kitware APT 저장소](https://apt.kitware.com/)에서 새 버전을 설치하세요.
- **첫 configure 가 `srf_engine` 에서 멈추거나 실패함** — GitHub 에서 srf-engine 을 clone 하는 중입니다. 네트워크를 확인하거나, 이 저장소 옆에 직접 clone 한 뒤 다시 configure 하세요.

## srf 프로젝트에서 사용하기

[시작하기 › 7](#7-내-프로젝트에서-사용하기) 처럼 라이브러리를 빌드에 추가한 뒤 node 를 만듭니다:

```cpp
#include "android_srf/nodes/sensor_server/sensor_server_node.hpp"

android_srf::SensorServerNode phone(context);  // USB: 소멸될 때까지 imu/data 와 diagnostics

// 와이파이로 쓰려면:
android_srf::SensorServerNode phone(context, "sensor_server", {{"host", std::string("192.168.0.20")}});
```

| Node parameter | 기본값 | 의미 |
|---|---|---|
| `enable_imu` | `true` | IMU 를 낸다. 실행 중 변경 가능 |
| `enable_gps` | `false` | 위치를 낸다. 켜면 앱이 폰의 GPS 를 켜고, 끄면 그 연결을 닫습니다. 실행 중 변경 가능 |
| `host` | `127.0.0.1` | IPv4 주소: `adb forward` 면 이 값, 와이파이면 폰의 주소 (읽기 전용) |
| `port` | `8080` | 앱의 포트, `adb forward` 면 이 컴퓨터 쪽 포트 (읽기 전용) |
| `imu_topic` | `imu/data` | topic 이름 (읽기 전용) |
| `imu_frame` | `imu_link` | IMU 의 frame (읽기 전용) |
| `gps_topic` / `gps_frame` | `gps/fix` / `gps` | 위치의 topic 과 frame (읽기 전용) |
| `diagnostics_period` / `data_timeout` | `1.0` / `1.0` s | 상태 보고 간격. 이만큼 데이터가 없으면 상태가 경고입니다. 실행 중 변경 가능 |
| `diagnostics_name` | `Android` | `diagnostics` 상태에 쓰이는 이름. 실행 중 변경 가능 |

node 는 자기 상태를 1초마다 `diagnostics` 로 publish 합니다: connected, imu_rate · gps_rate (Hz, 끄면 `off`), orientation (`on`, 폰에 그 센서가 없으면 `none`), bad_messages, sample_age (s), clock_offset (s: `header.stamp` 에서 폰의 원래 시각을 뺀 것), angular_speed (°/s), acceleration (벡터의 길이, 가만히 있으면 약 9.8).

### topic 켜고 끄기

`imu/data` 는 node 가 도는 동안 표준 parameter service `<node>/set_parameters` 로 켜고 끌 수 있습니다. 꺼진 동안 온 메시지는 해석하지 않고 버립니다. 연결은 그대로라 다시 켜면 바로 나오고, 끈 것을 고장으로 알리지 않습니다. 폰은 계속 재고 보냅니다. 폰의 배터리를 아끼려면 앱에서 STOP 을 누르거나 node 를 없애세요.

- 뷰어에서: Android 패널의 버튼 (웹, Qt) 이나 Android 화면에서 `1` · `2` 와 Enter (터미널) — [뷰어 플러그인](#뷰어-플러그인) 참고.
- 코드에서 (같은 머신이든 다른 머신이든):

```cpp
#include "srf_engine/msgs.hpp"
#include "srf_engine/parameter_rpc.hpp"

using namespace srf_engine::msgs::rcl_interfaces;
SetParametersRequest request;
request.parameters.push_back({"enable_imu", srf_engine::parameter_value_message(false)});
context.services().call<SetParametersRequest, SetParametersResponse>("sensor_server/set_parameters", request);
```

`srf` 명령에는 아직 parameter 명령이 없습니다.

### EKF 와 잇기

node 는 **TF 를 내지 않습니다**. [srf-localization](https://github.com/dooboostore-robotics/srf-localization) 의 EKF 가 `imu/data` 를 읽어 `odom → base_footprint` 를 냅니다. robot_localization 에서 늘 하듯, 바퀴에서 속도를, IMU 에서 회전 속도를 받습니다:

```cpp
#include "srf_localization/nodes/ekf_node.hpp"

std::vector<bool> wheels(15, false), gyro(15, false);
wheels[6] = wheels[11] = true;  // vx, vyaw
gyro[11] = true;                // vyaw
srf_localization::EkfNode ekf(context, "ekf_filter_node",
                              {{"odom0", std::string("odom")}, {"odom0_config", wheels}, {"imu0", std::string("imu/data")}, {"imu0_config", gyro}});
```

- EKF 에는 IMU 말고 움직임을 재는 것 (`odom0`) 이 있어야 합니다. 폰만으로는 위치가 나오지 않습니다.
- `EkfNode` 는 IMU 의 z 축 회전 속도를 온 그대로 쓰고 `imu_link` 를 보지 않습니다. 폰의 z 축은 화면에서 나오는 쪽입니다: **화면이 위를 보게 눕혀 붙이세요**. 폰의 위쪽이 어디를 향하는지는 여기서는 상관없습니다.
- 방향을 확인 없이 넣지 마세요: 나침반에 기대는 값이라 모터, 배터리, 철 바닥 가까이에서 돌아갑니다.
- frame 을 보고 데이터를 쓰는 다른 곳에는 로봇에서 `imu_link` 까지의 고정 TF 가 필요합니다. 쓰는 쪽이 줍니다 (예: URDF 의 고정 관절).

### 시각

폰은 측정값마다 폰이 켜진 뒤의 시간을 찍습니다. node 는 지금까지 가장 빨리 온 자이로 메시지로 그 시각을 이 컴퓨터의 시계로 옮기고 (전송은 늦어지기만 하므로), 시계가 서로 어긋나는 것을 따라가도록 차이를 1초에 0.1 ms 까지 늘립니다. 오는 길의 가장 짧은 지연만큼은 남습니다.

## 프로토콜

폰 앱 (WebSocket 서버) → `adb forward` 또는 와이파이 → JSON 글 메시지 → srf topic

node 는 `ws://<host>:<port>/sensors/connect?types=["android.sensor.gyroscope","android.sensor.accelerometer","android.sensor.rotation_vector"]` (퍼센트 인코딩) 에 붙어 측정값마다 메시지 하나를 받습니다:

```json
{"values": [0.31892395, -0.97802734, 10.049896], "timestamp": 3925657519043709, "accuracy": 2, "type": "android.sensor.accelerometer"}
```

앱의 [README](https://github.com/umer0586/SensorServer) 와 [wiki](https://github.com/umer0586/SensorServer/wiki/Using-Multiple-Sensors-On-Single-Websocket-Connection) 에 적혀 있는 것입니다. 기본 포트, 설정, 앱이 연결을 닫을 때 쓰는 번호는 소스를 읽어 알아냈습니다. 앱은 GPL-3.0 이고, 이 드라이버는 앱과 말만 주고받으며 코드는 베끼지 않았습니다.

## 아는 것과 짐작한 것

| | 문서에서 확인 | 짐작이거나 모르는 것 |
|---|---|---|
| 각속도 | rad/s, 축마다 반시계 방향이 + ([SensorEvent](https://developer.android.com/reference/android/hardware/SensorEvent), `TYPE_GYROSCOPE`) | — |
| 가속도 | m/s², **중력 포함**: 화면을 위로 눕혀 두면 z 가 +9.81 (`TYPE_ACCELEROMETER`). `sensor_msgs/Imu` 가 바라는 그대로입니다 | — |
| 축 | 폰을 원래 자세로 들었을 때 x 는 화면 오른쪽, y 는 위쪽, z 는 화면에서 나오는 쪽. 화면 그림이 돌아가도 바뀌지 않습니다. 태블릿은 원래 자세가 가로인 것이 많습니다 ([센서 좌표계](https://developer.android.com/develop/sensors-and-location/sensors/sensors_overview#sensors-coords)) | — |
| 방향 | x = 동, y = 자북, z = 위를 기준으로 한 폰의 단위 쿼터니언 x y z w (`TYPE_ROTATION_VECTOR`). w 는 Android 4.3 전에는 없을 수 있고, 그때는 나머지 셋으로 계산합니다. 다섯째 값 (방위 오차 추정, rad, -1 = 모름) 은 `Imu` 에 방위 오차만 적을 자리가 없어 쓰지 않습니다 | 로봇 위에서 나침반이 얼마나 맞는지 |
| 시계 | 폰이 켜진 뒤의 나노초, 잠든 시간 포함 (`timestamp`, `elapsedRealtimeNanos()` 와 같은 기준) | 그 폰의 센서 셋이 모두 이 약속을 지키는지. 안 지키는 센서의 값은 빠집니다 (-1) |
| GPS | 위도, 경도, 타원체 위 고도, 참 위치가 68 % 로 그 안에 있는 거리, `elapsedRealtimeNanos` ([Location](https://developer.android.com/reference/android/location/Location)). `/gps` 경로에서 위치마다 메시지 하나 ([wiki](https://github.com/umer0586/SensorServer/wiki/Getting-Data-From-GPS)) | 공분산: 그 성질을 가진 정규 분포로 봅니다. 고도의 오차가 없으면 옆 오차의 두 배로 봅니다. 시각은 위치가 가장 빨리 온 때의 지연만큼 늦습니다 |
| 빠르기 | 설정은 희망입니다. 앱은 200 Hz 까지 받고, 더 빠르려면 권한이 있어야 하는데 이 앱에는 있습니다 ([빈도 제한](https://developer.android.com/develop/sensors-and-location/sensors/sensors_overview#sensors-rate-limiting)) | 그 폰이 실제로 내는 빠르기 |

맞지 않는 것은 버립니다: JSON 이 아니거나 이 센서들이 아닌 메시지, 값이 3 개보다 적은 것, 숫자가 아니거나 ±10⁶ 을 넘는 값, 시각이 없는 것, 길이가 1 이 아닌 rotation vector, 지구에 없는 위치. 두 번 온 측정값은 한 번만 씁니다.

## 뷰어 플러그인

[srf-viz](https://github.com/dooboostore-robotics/srf-viz) 뷰어용 선택 플러그인입니다. topic 과 parameter service 만 쓰고 장치에는 손대지 않으므로, 다른 머신의 뷰어에서도 동작합니다. 3초 동안 아무것도 오지 않으면 "no data" 로 표시합니다.

- **메인 탭** (웹, Qt) — 시간 축 하나를 같이 쓰는 실시간 그래프입니다 (10 · 30 · 60 초, 멈춤 단추): 가속도, 도는 빠르기, 방향 (x 빨강, y 초록, z 파랑), 데이터마다 초당 횟수, 그리고 위치가 잡히면 GPS 오차. 데이터가 빈 곳은 잇지 않고 비워 둡니다. 그래프에 마우스를 대거나 ← → 를 누르면 그때의 값을 읽습니다. 옆에는 폰의 지금 자세가 나옵니다. 그릴 것이 없으면 왜 없는지와 할 일을 알려 줍니다.
- **오른쪽 패널** (웹, Qt) — 상태: 레벨과 메시지, 초당 횟수, 도는 빠르기, 가속도, 깨진 메시지 수, 값의 나이, 시계 차이, 위치. 그 아래 설정: 읽을 topic (로봇이 내는 것 가운데 고르거나 직접 적습니다. 다음에도 남습니다) 과 데이터마다 켜고 끄는 스위치 (node 의 `enable_*` parameter).
- **터미널** — 같은 상태 (위치는 빼고) 와 스위치가 있는 화면 하나. 그래프는 없습니다.

| 뷰어 | 라이브러리 (`viz/`) | 뷰어 main 에서 등록 | Plugin id |
|---|---|---|---|
| Qt | `android_srf::viz_qt` (`viz/qt/android_srf_qt_plugin.hpp`) | `android_srf::viz::register_qt_plugin(registry);` | `android` (탭과 dock "Android") |
| 터미널 | `android_srf::viz_tui` (`viz/tui/android_plugin.hpp`) | `registry.add("android", [] { return std::make_unique<android_srf::viz::AndroidTuiPlugin>(); });` | `android` (메인 메뉴, 키 `x` → "Android" 화면) |
| 웹 | `android_srf::viz_web` (`viz/web/android_srf_web_plugin.hpp`) | `android_srf::viz::register_web_plugin(registry);` | `android` (탭과 panel "Android") |

각 `register_*_plugin` 과 `AndroidTuiPlugin` 은 이름 둘을 선택 인자로 받습니다: node 의 `diagnostics_name` (기본값 `"Android"`) 과 스위치가 쓸 node 이름 (기본값 `"sensor_server"`)입니다. Qt 와 웹은 처음에 읽을 topic (`imu/data`, `gps/fix`) 도 받습니다. 사용자가 패널에서 고른 것이 이깁니다. 웹 플러그인의 `configure()` 가 이 저장소의 `viz/web/www` (`plugins/android.js` 가 들어 있음) 를 gateway 의 정적 폴더에 추가하므로, 앱에 JS 를 복사할 필요가 없습니다.

각 라이브러리는 해당 srf-viz target (`srf_viz::qt`, `srf_viz::tui`, `srf_viz::web`) 이 있을 때만 빌드됩니다. 앱 뷰어가 직접 `viz/` 를 추가합니다 — 여러 번 추가해도 안전합니다:

```cmake
add_subdirectory(<path>/android-srf/viz ${CMAKE_CURRENT_BINARY_DIR}/android_srf_viz)
target_link_libraries(my_viz_web PRIVATE android_srf::viz_web)   # 또는 android_srf::viz_qt · android_srf::viz_tui
```

이 저장소의 `CMakeLists.txt` 도 마지막에 `add_subdirectory(viz)` 가 있어서, srf-viz 가 드라이버보다 먼저 추가돼 있으면 플러그인을 빌드합니다.

## 시뮬레이터

`sim/` 에는 [srf-simulator](https://github.com/dooboostore-robotics/srf-simulator) 용 폰 `android_srf::sim::SimulatedSensorServer` 이 있습니다. 시뮬레이션의 로봇에 붙어 앱과 같은 방식으로 IMU 를 보내므로 (127.0.0.1 의 WebSocket 서버가 보내는 JSON) 진짜 `SensorServerNode` 가 거기에 연결합니다: 프로토콜 · 시계 맞추기 · 다시 연결하기 · 켜고 끄기가 모두 진짜와 같습니다. IMU 와, 따로 둔 연결로 1초마다 GPS 위치를 보냅니다.

```cmake
add_subdirectory(<path>/android-srf/sim ${CMAKE_CURRENT_BINARY_DIR}/android_srf_sim)  # srf-simulator 다음에
target_link_libraries(my_simulator PRIVATE android_srf::sim)
```

```cpp
#include "android_srf/nodes/sensor_server/sensor_server_node.hpp"
#include "android_srf/sim/simulated_sensor_server.hpp"

android_srf::sim::SimulatedSensorServerOptions options;
options.phone.rpy = {1.5708, 0.0, 1.5708};      // 로봇의 기준에서 본 붙인 각도 (rad)
android_srf::sim::SimulatedSensorServer phone(options);  // 시뮬레이터보다 오래 살아야 한다
simulator.add_plugin(phone);                    // 또는 phone.attach(...) 로 CameraMount 에
android_srf::SensorServerNode node(context, "sensor_server", {{"port", phone.port()}});
```

| 무엇 | 값 | 출처 |
|---|---|---|
| 회전 속도 · 가속도 | 폰이 붙은 자리의 참 자세에서, 값마다 잰 시각으로 보간 | — |
| 흰 잡음 | 8.0·10⁻⁵ rad/s/√Hz, 1.4·10⁻³ m/s²/√Hz | Bosch BMI160 을 111 시간 가만히 두고 잰 값: [TUM VI](https://arxiv.org/abs/1804.06120) |
| 바이어스의 흔들림 | 2.2·10⁻⁶ rad/s²/√Hz, 8.6·10⁻⁵ m/s³/√Hz | 같음 |
| 시작 바이어스 | σ 0.002 rad/s, 0.05 m/s² | 가정 |
| 폰의 시계 | 5000 초에서 시작, 20 ppm 빠름 | 가정 |
| 지연 | 3 ms + 흔들림 (σ 2 ms), 다만 시뮬레이션 한 걸음 (10 ms) 보다 짧지 않음 | 가정 |
| 가속도의 중력 | 들어 있음 | Android 의 `TYPE_ACCELEROMETER` |
| 방향 | 기울기는 참값, 방위는 일정한 오차 (σ 10°). 월드의 x 가 동쪽, y 가 북쪽 | 가정 |
| GPS | 로봇의 참 위치를 `options.gps_origin` (북위 45°, 동경 10°, 100 m) 둘레에 놓은 것. 오차는 1분쯤에 걸쳐 떠돈다: 옆으로 σ 3 m, 위로 6 m | 가정: 하늘이 트인 곳 |

모두 옵션입니다 (`options.phone`: srf-simulator 의 `sensors/phone_imu.hpp`). `noisy = false` 면 잡음이 꺼집니다. seed 가 같으면 값도 같습니다. `imu/data` 의 시각은 0.3 배속에서 5 배속까지 늘 10 ms 늦었습니다. 20 배속에서는 컴퓨터가 50 ms 만 멈칫해도 node 에게는 1 초라 시각 하나가 튈 수 있습니다. `sim/` 은 srf-simulator 에 그 헤더가 있을 때만 빌드됩니다.

## 다른 앱 붙이기

`nodes/sensor_server/` 옆에 그 앱의 폴더를 만듭니다 — `include/android_srf/nodes/<앱>/`, `src/nodes/<앱>/`, `tests/<앱>/` — 그 안에 메시지 파서 (순수 함수) 와 node 를 둡니다. 앱이 WebSocket 서버라면 연결은 `WebSocketClient`, 시각은 `ClockOffset` 을 node 가 들고 씁니다. 그리고 [지원 앱](#지원-앱) 표에 한 줄을 더합니다.

## 디렉터리 구조

```
include/android_srf/  web_socket_client.hpp  clock_offset.hpp   앱과 상관없는 것
                      nodes/sensor_server/                      앱마다 폴더 하나: sensor_server_node.hpp  sensor_server_protocol.hpp  imu_assembler.hpp
src/                  같은 짜임
tests/                test_web_socket_client.cpp  test_clock_offset.cpp  sensor_server/
sim/                  srf-simulator 용 가짜 폰, 테스트도 쓰는 대역 (fake_phone.hpp) — "시뮬레이터" 참고
viz/                  뷰어 플러그인: core/ qt/ tui/ web/ (+ web/www/plugins/android.js) — "뷰어 플러그인" 참고
```

## 라이선스

MIT — [LICENSE](LICENSE) 참고.
