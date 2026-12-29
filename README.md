English · [한국어](README_KO.md)

# android-srf

**An Android phone as a motion sensor.** Start a free sensor app, connect by USB or Wi-Fi, and its gyroscope, accelerometer and orientation arrive as `imu/data`. [See it on the site](https://dooboostore-robotics.github.io/package/android-srf).

![Drawing of how the phone lies, next to its sensor values](docs/images/front/hero.jpg)

*How the phone lies, and what it sends, in the web viewer. Simulated phone; not tried with a real one yet.*

| Three sensors, one message | GPS if you want it | It says what is wrong |
|---|---|---|
| Gyroscope, accelerometer and orientation come separately from the phone. The node joins them by time. | Off at first. The phone’s GPS is used only while the topic is on. | App not started, wrong port, no answer: `diagnostics` tells what to do. |

## Try it: without a phone

A test plays the phone and runs the real node on it for three seconds at 200 Hz. No message is lost:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j 4
SRF_TEST_FILTER=sensor_server_node_loses_nothing ./build/android_srf_tests
```

```text
running 27 tests
    600 of 600 messages, arrival interval p50 5.00 p95 5.12 max 5.35 ms
[ OK ] sensor_server_node_loses_nothing_at_200_hz
all tests passed (1 ran)
```

[Getting started](#getting-started) lists what to install first. With your phone, continue at [On the phone](#on-the-phone).

## What is inside

Android phone driver for [srf](https://github.com/dooboostore-robotics/srf), the ROS 2–style C++ robotics framework: start a sensor app on the phone, connect it with a USB cable or over Wi-Fi, and its gyroscope, accelerometer and orientation arrive as `imu/data`. You need neither ROS 2 nor an app of your own.

## Supported apps

| App | Made by | Get it | Node | State |
|---|---|---|---|---|
| **SensorServer** | Umer Farooq | [F-Droid](https://f-droid.org/packages/github.umer0586.sensorserver/) · [GitHub](https://github.com/umer0586/SensorServer) (free, GPL-3.0, Android 6.0 or newer) | `android_srf::SensorServerNode` | Works against a stand-in for the phone. **Not yet tried with a real Android phone.** |

It ships the layers you need on a robot:

| Layer | Class | What it does |
|---|---|---|
| **Node** | `android_srf::SensorServerNode` | **The one thing to create.** Reads the app's messages, publishes `imu/data`, `gps/fix` when enabled, and its health. Configured through srf parameters. |
| Message parser | `android_srf::sensor_server` | Pure functions (no network): one JSON message in, one checked reading out. Unit-tested. |
| Joining | `android_srf::sensor_server::ImuAssembler` | Pure calculation: readings of three sensors, each with its own time, become one `Imu` message. Unit-tested. |
| Connection | `android_srf::WebSocketClient` | Any app: a small WebSocket client on its own thread; reconnects, and says in words what is missing. |
| Clock | `android_srf::ClockOffset` | Any app: maps the phone's timestamps onto this computer's clock. Unit-tested. |

## Flow

```mermaid
flowchart LR
    A["SensorServer app<br/>on the phone"] -->|"USB (adb forward)<br/>or Wi-Fi"| N["SensorServerNode"]
    N -->|imu/data| E["ekf<br/>visual_odometry"]
    N -->|"gps/fix<br/>(when enabled)"| U["your nodes"]
    N -->|diagnostics| V["viewer panel<br/>what is wrong"]
    V -->|"enable_*"| N
```

Parts, threads and one session from start to end: [architecture](docs/architecture.md). What the app sends: [messages](docs/messages.md). Losses and arrival times: [Measured](#measured).

## On the phone

1. Install the app and open its **Settings**.
2. Set **Sampling Rate** to `5000`. It is the time between two readings in microseconds, so this asks for 200 Hz. **The app comes with 200000, which is only 5 Hz.** Allowed are 0 (as fast as the phone can) to 200000. Android takes the number as a wish: see the rate you get in `imu_rate`.
3. For a USB cable turn on **LocalHost**; for Wi-Fi leave it off.
4. Go back and tap **START**. Settings are read at this moment: after a change tap **STOP** and **START**.
5. Connect it, one of the two:
   - **USB** (steadier, and nobody else can read along): turn on [USB debugging](https://developer.android.com/studio/debug/dev-options) on the phone, plug it in, accept the question on its screen, and run this on the computer (needs `adb`, and a phone):

     ```bash
     adb forward tcp:8080 tcp:8080
     ```

     Run it again each time the phone was unplugged. The first port is the one on this computer: when 8080 is taken there — srf's web viewer often runs on it — use for example `adb forward tcp:18080 tcp:8080` and set the node's `port` to 18080.
   - **Wi-Fi**: phone and robot on the same network. Set the node's `host` and `port` to the address the app shows. The app has no password and no encryption: anyone on that network can read the sensors.

(From the app's README and source, version 7.2.1; names may differ between versions.)

## Topics

| Data | Topic (default) | Type | Frame | Rate | Published |
|---|---|---|---|---|---|
| IMU: gyroscope, acceleration, orientation | `imu/data` | `Imu` | `imu_link` | as set in the app, one message per gyroscope reading | `enable_imu` (**on** by default) |
| GPS | `gps/fix` | `NavSatFix` | `gps` | about 1 Hz under the open sky | `enable_gps` (off by default: it tells where you are) |
| Magnetic field, air pressure | — | — | — | — | not supported: srf-engine has no `MagneticField` and `FluidPressure` messages yet |

With the stand-in at 200 Hz (600 messages a second, as each sensor sends its own) no reading is lost.

### How the three sensors become one message

The app sends each sensor on its own, and each reading has its own time. The node sends one `Imu` for **each gyroscope reading, with its time**, and interpolates acceleration and orientation to that time (between the reading before and the one after). The gyroscope leads because its values are the ones that get integrated: they must be neither repeated nor moved in time. Interpolating instead of taking the latest value keeps fast motion right — at 200 Hz the latest value is up to 5 ms old — and costs the wait for the next reading, usually one period.

The wait is 0.1 s at most. A value that is not known within 0.1 s of the gyroscope's time is left out and marked with -1 in the first element of its covariance, as in ROS. All other covariances are zero (unknown). A phone without a rotation vector sensor is handled the same way: the app refuses the first connection, the node asks again without that sensor and shows `orientation: none`.

## Getting started

Copy the blocks in order — no phone needed. Steps 3 to 6 and the CMake project of step 7 were run on Ubuntu 24.04 (GCC 13, CMake 3.28); macOS has not been tried yet.

### 1. Prerequisites

CMake 3.25 or newer, a C++20 compiler, git, zlib, zstd and libsodium (for srf-engine). The driver itself uses only POSIX sockets.

- **Ubuntu** — the packages `build-essential`, `cmake`, `git`, `zlib1g-dev`, `libzstd-dev`, `libsodium-dev`, and `adb` for a phone on USB.
- **macOS** — the Xcode Command Line Tools, CMake and `zstd`, `libsodium`, and [Android's platform tools](https://developer.android.com/tools/releases/platform-tools) for `adb`.

### 2. Get the source

```bash
git clone https://github.com/dooboostore-robotics/android-srf.git && cd android-srf
```

### 3. Configure

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

The driver needs [srf-engine](https://github.com/dooboostore-robotics/srf-engine). If a checkout sits next to this repo (`../srf-engine`, or `-DSRF_ENGINE_DIR=/path`) it is used; otherwise the first configure downloads it from GitHub (`-DSRF_ENGINE_GIT_TAG=main`), so it needs network access.

### 4. Build

```bash
cmake --build build -j 4
```

### 5. Test

```bash
ctest --test-dir build --output-on-failure
```

You should see `100% tests passed, 0 tests failed out of 1` (`android_srf_tests`: WebSocket client, clock, message parser, joining, node).

### 6. Try it

```bash
SRF_TEST_FILTER=sensor_server_node ./build/android_srf_tests
```

This runs `SensorServerNode` against a stand-in for the phone ([simulator/include/android_srf/simulator/fake_phone.hpp](simulator/include/android_srf/simulator/fake_phone.hpp), a WebSocket server) and checks that it publishes the IMU, loses nothing at 200 Hz, is switched off and on while it runs, opens the GPS only while it is enabled, connects again, does without a rotation vector, says what is wrong, and ends quickly. You should see twelve `[ OK ] sensor_server_node_…` lines, the measured arrival interval, and `all tests passed (12 ran)`. With a phone, follow [On the phone](#on-the-phone) and create the node as shown in [Use it in your srf project](#use-it-in-your-srf-project).

### 7. Use it in your project

With CMake's FetchContent — nothing to clone by hand (srf-engine comes along unless your project already has `srf_engine::srf_engine`):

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

Or add it as a git submodule next to srf-engine and use `add_subdirectory`, engine first (what [srf-examples](https://github.com/dooboostore-robotics/srf-examples) does).

`GIT_TAG main` follows the latest commit; pin a commit hash for reproducible builds. The code to create the node is in the next section.

### 8. Troubleshooting

The node says what is wrong in the log and on `diagnostics` (and so in the viewer panel):

| Message | What to do |
|---|---|
| `nothing listens on 127.0.0.1:8080 - plug the phone in and run: adb forward …` | Run that command. It is forgotten when the phone is unplugged. With `unauthorized` in `adb devices`, accept the question on the phone. |
| `127.0.0.1:8080 took the connection and did not answer - …` | `adb forward` works, but nothing listens on the phone: open the app and tap START. **LocalHost** must be on, and the port in the app must be the second one of `adb forward`. |
| `… refuses the connection - …` | Wi-Fi: open the app, tap START, and compare `port` with the one the app shows. |
| `no answer from … - …` | Wi-Fi: compare `host` with the address the app shows. Some networks (guests, offices) keep devices apart: use the cable. |
| `host must be an IPv4 address …` | Names such as `localhost` are not looked up. |
| `what listens on … is not the app's server` | Another program has this port. Use another local port, see [On the phone](#on-the-phone). |
| `only 5 Hz - set Sampling Rate to 5000 …` | Shown below 50 Hz. The number is in microseconds; STOP and START after the change. |
| `connected, but no … data - …` | That sensor is silent. STOP and START the server in the app. |
| `the app closed the connection (4001: …)` | The phone lacks a sensor. Without a rotation vector the node goes on by itself; without gyroscope or accelerometer this phone cannot be used. |
| `the app closed the connection (4004: Server stopped)` | Tap START. The node tries again every second. |
| `the app closed the connection or sent nothing for 3 s - …` | Check that the app is running and that Android did not stop it to save battery. |
| `the app sent a broken WebSocket frame` / `… a message of more than 64 KiB` | What answers is not this app, or the app has a fault. The node connects again. |
| `messages with an unexpected form are dropped (bad_messages)` | Together with `no … data`: srf's web viewer listens on this port (8080), not the phone. Use another local port, see [On the phone](#on-the-phone). Otherwise the app sends something this driver does not expect: please open an issue with the app version and the phone model. |
| `connected, everything is off` | Not a fault: `enable_imu` and `enable_gps` are false. |
| `connected, but no gps - the app closed the connection (…)` | Allow the app to use the location in the phone's settings. |
| `connected, but no gps fix - …` | Turn the phone's location on and go outside: shown 11 s after the last fix. |

Building:

- **`CMake 3.25 or higher is required`** — your CMake is too old (Ubuntu 22.04 ships 3.22). Install a newer one from [Kitware's APT repository](https://apt.kitware.com/).
- **The first configure hangs or fails at `srf_engine`** — it is cloning srf-engine from GitHub. Check the network, or clone it yourself next to this repo and configure again.

## Use it in your srf project

Add the library to your build as in [Getting started › 7](#7-use-it-in-your-project), then create the node:

```cpp
#include "android_srf/nodes/sensor_server/sensor_server_node.hpp"

android_srf::SensorServerNode phone(context);  // USB: imu/data and diagnostics, until it is destroyed

// or over Wi-Fi, with the address the app shows:
// android_srf::SensorServerNode phone(context, "sensor_server", {{"host", std::string("PHONE_IP")}});
```

| Node parameter | Default | Meaning |
|---|---|---|
| `enable_imu` | `true` | Publish the IMU. Changeable at run time |
| `enable_gps` | `false` | Publish the position. The app turns the phone's GPS on for it; off closes that connection. Changeable at run time |
| `host` | `127.0.0.1` | IPv4 address: this one with `adb forward`, the phone's over Wi-Fi (read-only) |
| `port` | `8080` | The app's port, or the local one of `adb forward` (read-only) |
| `imu_topic` | `imu/data` | Topic name (read-only) |
| `imu_frame` | `imu_link` | Frame of the IMU (read-only) |
| `gps_topic` / `gps_frame` | `gps/fix` / `gps` | Topic and frame of the position (read-only) |
| `diagnostics_period` / `data_timeout` | `1.0` / `1.0` s | Health report interval; without data for this long (GPS: 10 s more) the status is a warning. Changeable at run time |
| `diagnostics_name` | `Android` | Name in the `diagnostics` status. Changeable at run time |

The node publishes its health on `diagnostics` once a second: connected, imu_rate · gps_rate (Hz, or `off`), orientation (`on`, or `none` when the phone has no such sensor), bad_messages, sample_age (s), clock_offset (s: `header.stamp` minus the phone's own time), angular_speed (°/s), acceleration (the length of the vector, about 9.8 at rest).

`SensorServerNode` has states ([lifecycle](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/lifecycle.md)): `active` with the first data of the phone, `inactive` while there is no connection, and `active` again when the data is back. `sensor_server/change_state` with `deactivate` stops all its topics and keeps the connections, `cleanup` closes them; a node a person deactivated stays off until a person activates it. No app needs to do anything.

### Switching the topic on and off

`imu/data` can be switched while the node runs, through its standard parameter service `<node>/set_parameters`. While it is off, messages are thrown away without being decoded. The connection stays, so the data is back at once, and nothing is reported as a fault. The phone goes on measuring and sending; to save its battery, tap STOP in the app or destroy the node.

- In a viewer: the buttons of the Android panel (web, Qt) or `1`, `2` and Enter on the Android screen (terminal) — see [Viewer plugins](#viewer-plugins).
- From code, on the same machine or another one:

```cpp
#include "srf_engine/msgs.hpp"
#include "srf_engine/parameter_rpc.hpp"

using namespace srf_engine::msgs::rcl_interfaces;
SetParametersRequest request;
request.parameters.push_back({"enable_imu", srf_engine::parameter_value_message(false)});
context.services().call<SetParametersRequest, SetParametersResponse>("sensor_server/set_parameters", request);
```

- From a terminal, with the [srf](https://github.com/dooboostore-robotics/srf) command: `srf param set sensor_server enable_imu false`.

### With an EKF

The node publishes **no TF**. The EKF of [srf-localization](https://github.com/dooboostore-robotics/srf-localization) reads `imu/data` and publishes `odom → base_footprint`. As usual with robot_localization, the wheels give the speeds and the IMU the turn rate:

```cpp
#include "srf_localization/nodes/ekf_node.hpp"

std::vector<bool> wheels(15, false), gyro(15, false);
wheels[6] = wheels[11] = true;  // vx, vyaw
gyro[11] = true;                // vyaw
srf_localization::EkfNode ekf(context, "ekf_filter_node",
                              {{"odom0", std::string("odom")}, {"odom0_config", wheels}, {"imu0", std::string("imu/data")}, {"imu0_config", gyro}});
```

- The EKF needs something that measures motion next to the IMU (`odom0`): a phone alone gives no position.
- `EkfNode` uses the turn rate about the IMU's z axis as it comes and does not look at `imu_link`. The phone's z axis comes out of the screen: **lay the phone flat, screen up**. Which way its top points does not matter for this.
- Do not feed the orientation in without a check: it leans on the compass, which motors, batteries and steel floors turn away.
- Everything else that uses the data by its frame needs the fixed transform from the robot to `imu_link`. It is yours to give, for example as a fixed joint in the URDF.

### Time stamps

The phone stamps every reading with the time since it started. The node maps that onto this computer's clock with the fastest gyroscope messages it has seen (transfer only ever adds delay) and lets the offset creep up by 0.1 ms per second to follow clock drift. What is left in is the shortest delay on the way.

## Protocol

phone app (WebSocket server) → `adb forward` or Wi-Fi → JSON text messages → srf topics

The node connects to `ws://<host>:<port>/sensors/connect?types=["android.sensor.gyroscope","android.sensor.accelerometer","android.sensor.rotation_vector"]` (percent-encoded) and gets one message per reading:

```json
{"values": [0.31892395, -0.97802734, 10.049896], "timestamp": 3925657519043709, "accuracy": 2, "type": "android.sensor.accelerometer"}
```

This is described in the app's [README](https://github.com/umer0586/SensorServer) and [wiki](https://github.com/umer0586/SensorServer/wiki/Using-Multiple-Sensors-On-Single-Websocket-Connection). The default port, the settings and the codes the app closes a connection with were learned by reading its source. The app is GPL-3.0; this driver only talks to it, and no code was copied from it.

## What is known and what is assumed

| | From the documents | Assumed, or not known |
|---|---|---|
| Angular velocity | rad/s, counter-clockwise positive about each axis ([SensorEvent](https://developer.android.com/reference/android/hardware/SensorEvent), `TYPE_GYROSCOPE`) | — |
| Acceleration | m/s², **gravity included**: +9.81 on z when the phone lies flat, screen up (`TYPE_ACCELEROMETER`) — as `sensor_msgs/Imu` wants it | — |
| Axes | x to the right of the screen, y to its top, z out of it, in the phone's natural position; they do not turn with the picture on the screen. For many tablets the natural position is landscape ([sensor coordinate system](https://developer.android.com/develop/sensors-and-location/sensors/sensors_overview#sensors-coords)) | — |
| Orientation | Unit quaternion x y z w of the phone against x = east, y = magnetic north, z = up (`TYPE_ROTATION_VECTOR`). w was optional before Android 4.3; it is then computed from the other three. The fifth value (estimated heading error in rad, -1 = unknown) is not used, because `Imu` has no place for the heading error alone | How good the compass is on your robot |
| Clock | Nanoseconds since the phone started, including sleep (`timestamp`, the time base of `elapsedRealtimeNanos()`) | That all three sensors of your phone follow this. If one does not, its values are left out (-1) |
| GPS | Latitude, longitude, altitude above the ellipsoid, the distance within which the true place is in 68 % of all cases, and `elapsedRealtimeNanos` ([Location](https://developer.android.com/reference/android/location/Location)). One message per fix on the path `/gps` ([wiki](https://github.com/umer0586/SensorServer/wiki/Getting-Data-From-GPS)) | The covariances: a normal distribution with that property. Without an error for the altitude, twice the one across. The stamp is late by the shortest time a fix took to arrive |
| Rate | The setting is a wish. Apps get 200 Hz at most, unless they have a permission for more, which this app has ([rate limiting](https://developer.android.com/develop/sensors-and-location/sensors/sensors_overview#sensors-rate-limiting)) | What your phone reaches |

This driver drops what does not fit: messages that are not JSON or not one of these sensors, fewer than 3 values, values that are not numbers or beyond ±10⁶, no timestamp, rotation vectors whose length is not 1, and positions that are not on Earth. A reading that comes twice is used once.

## Measured

On a laptop against the stand-in for the phone, one run of the tests (2026-12-23). **Nothing was measured with a real Android phone**, and not measured yet on a robot.

| What | Result |
|---|---|
| `imu/data` with all three sensors at 200 Hz for 3 s | 600 of 600 messages |
| Time between two of them | half within 5.00 ms, 95 % within 5.38 ms, longest 8.30 ms |

Not known: the rate a phone reaches, the delay and losses over USB and Wi-Fi, CPU load, how good the orientation is.

## Viewer plugins

![Android tab of the web viewer: graphs of acceleration, turning speed, orientation and message rate, the way the phone is held, and the status panel](docs/images/android-view.png)

*The web plugin with the simulated phone lying flat on a robot that is not moving. This is not a real Android phone.*

Optional plugins for the [srf-viz](https://github.com/dooboostore-robotics/srf-viz) viewers. They use only topics and the parameter service, never the device, so they work from a viewer on another machine. "no data" when nothing arrived for 3 s.

- **Main tab** (web, Qt) — live graphs on one time axis (10, 30 or 60 s, with a pause button): acceleration, turning speed and orientation (x red, y green, z blue), messages per second of each kind of data, and the GPS error once there is a fix. Gaps in the data stay open. Point at a graph, or press ← →, to read the values at that moment. Beside them the phone's attitude. When there is nothing to draw, the tab says why and what to do.
- **Right panel** (web, Qt) — status: level and message, rates, turning speed, acceleration, bad messages, sample age, clock offset, position. Then the settings: which topics to read (a list of those the robot has, or type one; kept for the next time) and an on/off switch for each kind of data (the node's `enable_*` parameters).
- **Terminal** — one screen with the same status (without the position) and switches, no graphs.

| Viewer | Library (`viz/`) | Register in the viewer's main | Plugin id |
|---|---|---|---|
| Qt | `android_srf::viz_qt` (`viz/qt/android_srf_qt_plugin.hpp`) | `android_srf::viz::register_qt_plugin(registry);` | `android` (tab and dock "Android") |
| Terminal | `android_srf::viz_tui` (`viz/tui/android_plugin.hpp`) | `registry.add("android", [] { return std::make_unique<android_srf::viz::AndroidTuiPlugin>(); });` | `android` (main menu, key `x` → "Android" screen) |
| Web | `android_srf::viz_web` (`viz/web/android_srf_web_plugin.hpp`) | `android_srf::viz::register_web_plugin(registry);` | `android` (tab and panel "Android") |

Each `register_*_plugin` and `AndroidTuiPlugin` take two optional names: the node's `diagnostics_name` (default `"Android"`) and the node's own name (default `"sensor_server"`), which the switches use. The Qt and web ones also take the topics to start with (`imu/data`, `gps/fix`); what the user picks in the panel wins. The web plugin's `configure()` adds this repo's `artifacts/viz/web` (holding `android_srf.js`, built from `viz/web/front/*.ts`) to the gateway's static folders, so the app needs no copy of the JS.

Each library is built only where its srf-viz target exists (`srf_viz::qt`, `srf_viz::tui`, `srf_viz::web`). An app viewer adds `viz/` itself — adding it more than once is safe:

```cmake
add_subdirectory(<path>/android-srf/viz ${CMAKE_CURRENT_BINARY_DIR}/android_srf_viz)
target_link_libraries(my_viz_web PRIVATE android_srf::viz_web)   # or android_srf::viz_qt · android_srf::viz_tui
```

This repo's own `CMakeLists.txt` also ends with `add_subdirectory(viz)`, which builds the plugins when srf-viz was added before the driver.

## Simulator

`simulator/` has a phone for [srf-simulator](https://github.com/dooboostore-robotics/srf-simulator): `android_srf::simulator::SimulatedSensorServer`. It is fixed to a robot of the simulation and sends its IMU the way the app does (JSON from a WebSocket server on 127.0.0.1), so the real `SensorServerNode` connects to it: protocol, clock mapping, reconnects and switches are the real ones. It sends the IMU, and a GPS fix each second on the connection for it.

```cmake
add_subdirectory(<path>/android-srf/simulator ${CMAKE_CURRENT_BINARY_DIR}/android_srf_simulator)  # after srf-simulator
target_link_libraries(my_simulator PRIVATE android_srf::simulator)
```

```cpp
#include "android_srf/nodes/sensor_server/sensor_server_node.hpp"
#include "android_srf/simulator/simulated_sensor_server.hpp"

android_srf::simulator::SimulatedSensorServerOptions options;
options.phone.rpy = {1.5708, 0.0, 1.5708};      // how it is mounted, seen from the robot's base (rad)
android_srf::simulator::SimulatedSensorServer phone(options);  // must outlive the simulator
simulator.add_plugin(phone);                    // or phone.attach(...) a CameraMount
android_srf::SensorServerNode node(context, "sensor_server", {{"port", phone.port()}});
```

| What | Value | Where from |
|---|---|---|
| Turn rate, acceleration | from the robot's true pose at the place of the phone, interpolated to the time of each reading | — |
| Rate | 200 Hz (`options.phone.rate`) | Sampling Rate 5000 in the app |
| White noise | 8.0·10⁻⁵ rad/s/√Hz, 1.4·10⁻³ m/s²/√Hz | Bosch BMI160, still for 111 hours: [TUM VI](https://arxiv.org/abs/1804.06120) |
| Bias walk | 2.2·10⁻⁶ rad/s²/√Hz, 8.6·10⁻⁵ m/s³/√Hz | the same |
| Bias at the start | σ 0.002 rad/s, 0.05 m/s² | assumed |
| The phone's clock | starts at 5000 s, 20 ppm fast | assumed |
| Delay | 3 ms + jitter (σ 2 ms), but never less than one simulation step (10 ms) | assumed |
| Gravity in the acceleration | included | Android's `TYPE_ACCELEROMETER` |
| Orientation | true tilt, constant heading error of σ 10°; the world's x is east, y north | assumed |
| GPS | the robot's true position around `options.gps_origin` (45° N 10° E, 100 m), with an error that wanders within about a minute: σ 3 m across, 6 m up | assumed: open sky |

All of these are options (`options.phone`: srf-simulator's `sensors/phone_imu.hpp`); `noisy = false` switches the noise off. The same seed gives the same values. The stamps of `imu/data` were a constant 10 ms late from 0.3 to 5 times real time (measured then, 2026-12-22); at 20 times, a hiccup of the computer of 50 ms is a whole second for the node and can throw single stamps off. `simulator/` is built only where srf-simulator has that header.

## Adding another app

Give it its own folder next to `nodes/sensor_server/` — `include/android_srf/nodes/<app>/`, `src/nodes/<app>/`, `tests/<app>/` — with a parser of its messages (pure functions) and a node. If the app runs a WebSocket server, let the node hold a `WebSocketClient`; take a `ClockOffset` for the stamps. Then add a line to [Supported apps](#supported-apps).

## Layout

```
include/android_srf/  web_socket_client.hpp  clock_offset.hpp   any app
                      nodes/sensor_server/                      one folder per app: sensor_server_node.hpp  sensor_server_protocol.hpp  imu_assembler.hpp
src/                  the same
tests/                test_web_socket_client.cpp  test_clock_offset.cpp  sensor_server/
simulator/                  simulated phone for srf-simulator, and the fake (fake_phone.hpp) the tests use — see "Simulator"
viz/                  viewer plugins: core/ qt/ tui/ web/ — see "Viewer plugins"
```

## License

MIT — see [LICENSE](LICENSE).
