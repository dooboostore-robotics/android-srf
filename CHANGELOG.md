# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project adheres to
[Semantic Versioning](https://semver.org/spec/v2.0.0.html). No version has been released yet.

## [Unreleased]

Not yet tried with a real Android phone: tested against a stand-in for the app.

### Changed

- Terminal viewer: the menu key of the Android screen is `x` (`a` is the Apps screen of srf-viz).

### Fixed

- `SensorServerNode` no longer reports "the app closed the connection…" on `diagnostics` and in the log while it is being destroyed.

### Added

- Simulated phone for srf-simulator (`sim/`, `android_srf::sim::SimulatedSensorServer`): its IMU from the robot's true motion, sent by a WebSocket server to the real node. The tests use the same server.
- `android_srf::SensorServerNode` (app: SensorServer by Umer Farooq): publishes gyroscope, acceleration and orientation as `imu/data`, and its health on `diagnostics`. The topic can be switched at run time (`enable_imu` through `<node>/set_parameters`). Goes on without orientation when the phone has no rotation vector sensor. Publishes no TF. Magnetic field, air pressure and GPS are not read: srf-engine has no messages for them.
- `android_srf::sensor_server`: pure parser of the app's JSON messages. `ImuAssembler`: one `Imu` per gyroscope reading, with acceleration and orientation interpolated to its time.
- `WebSocketClient`: small WebSocket client for any app that runs a server, on its own thread; checks the handshake and every frame, reconnects, and says in words what is missing. `ClockOffset`: the phone's timestamps on this computer's clock.
- One folder per supported app: `nodes/sensor_server/`.
- Viewer plugins for srf-viz (`viz/`): Qt `android_srf::viz_qt`, terminal `android_srf::viz_tui` and web `android_srf::viz_web` (`plugins/android.js`) — the state of the phone and a switch for the IMU; built only where the srf-viz targets exist.
- One-step build: when srf-engine is not next to the repo, CMake fetches it from GitHub (`SRF_ENGINE_GIT_TAG`, default `main`).
- Tests (`android_srf_tests`): WebSocket client, clock, parser, joining and node against a stand-in for the phone.
