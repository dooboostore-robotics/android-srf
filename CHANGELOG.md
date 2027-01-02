# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project adheres to
[Semantic Versioning](https://semver.org/spec/v2.0.0.html). No version has been released yet.

## [Unreleased]

Not yet tried with a real Android phone: tested against a stand-in for the app.

### Changed

- The texts of the viewer plugins are in `configs/lang/` (were in `artifacts/lang/`). A plugin gives the folder to the viewer (`add_lang` of srf-viz), so they are read at start and not built in.
- Terminal: the tab calls through `ServiceService` (needs the srf-viz with `core/services/`).
- Web: the panel and the tab are classes, one a file, given as `export default` (`SrfViz.PluginDefinition` of srf-viz); the elements are `<android-srf-panel>` and `<android-srf-view>`. They look and work as before.
- `SensorServerNode` is a `LifecycleNode` (srf-engine): active with the first data of the phone, inactive while there is no connection, and it can be switched off with `sensor_server/change_state`. It starts by itself as before.
- **Breaking**: the folder `sim/` is `simulator/` (`android_srf/simulator/`, target `android_srf::simulator`, namespace `simulator`).
- The web plugin is written in TypeScript with SWC (`viz/web/front/*.ts`) and built into one file, `artifacts/viz/web/android_srf.js`, served as `/android_srf.js` (was `/plugins/android.js`). It looks and works as before, and needs a srf-viz that serves `/swc.js`.
- The texts of the viewer plugins are in `artifacts/lang/`, one file per language, and shown in the language of the viewer (see "Texts in other languages" of srf-engine).
- `WebSocketClient` pings the app after a second of silence: a connection that has nothing to say stays, one that is dead still ends after 3 s.
- Terminal viewer: the menu key of the Android screen is `x` (`a` is the Apps screen of srf-viz).

### Fixed

- Qt: the switches of the streams do not hold up the window while the robot does not answer.
- `SensorServerNode` no longer reports "the app closed the connection…" on `diagnostics` and in the log while it is being destroyed.

### Added

- GPS: `gps/fix` (`NavSatFix`), off until `enable_gps` is set, as it tells where you are; on a connection of its own, so that the phone's GPS runs only then. `gps_rate` and `clock_offset` in `diagnostics`. Needs an srf-engine with `NavSatFix`. The simulated phone sends fixes too.
- Viewers (web, Qt): a main tab "Android" with live graphs of the IMU, of messages per second and of the GPS error, and the phone's attitude. The right panel keeps status, position and settings, and the topics to read can be picked there.
- Simulated phone for srf-simulator (`sim/`, `android_srf::sim::SimulatedSensorServer`): its IMU from the robot's true motion, sent by a WebSocket server to the real node. The tests use the same server.
- `android_srf::SensorServerNode` (app: SensorServer by Umer Farooq): publishes gyroscope, acceleration and orientation as `imu/data`, and its health on `diagnostics`. The topic can be switched at run time (`enable_imu` through `<node>/set_parameters`). Goes on without orientation when the phone has no rotation vector sensor. Publishes no TF. Magnetic field and air pressure are not read: srf-engine has no messages for them.
- `android_srf::sensor_server`: pure parser of the app's JSON messages. `ImuAssembler`: one `Imu` per gyroscope reading, with acceleration and orientation interpolated to its time.
- `WebSocketClient`: small WebSocket client for any app that runs a server, on its own thread; checks the handshake and every frame, reconnects, and says in words what is missing. `ClockOffset`: the phone's timestamps on this computer's clock.
- One folder per supported app: `nodes/sensor_server/`.
- Viewer plugins for srf-viz (`viz/`): Qt `android_srf::viz_qt`, terminal `android_srf::viz_tui` and web `android_srf::viz_web` (`plugins/android.js`) — the state of the phone and a switch for the IMU; built only where the srf-viz targets exist.
- One-step build: when srf-engine is not next to the repo, CMake fetches it from GitHub (`SRF_ENGINE_GIT_TAG`, default `main`).
- Tests (`android_srf_tests`): WebSocket client, clock, parser, joining and node against a stand-in for the phone.
