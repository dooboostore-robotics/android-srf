#pragma once
// A simulated Android phone that runs the SensorServer app, fixed to a robot of srf-simulator. It has no node of its own:
// the real SensorServerNode connects to its WebSocket server, so protocol, clock and reconnects are the real ones.
//   simulator::SimulatedSensorServer phone;           // must outlive the Simulator
//   simulator.add_plugin(phone);                // or attach(): needs the robot's CameraMount (its true pose)
//   SensorServerNode node(context, "sensor_server", {{"port", phone.port()}});
// Gyroscope, accelerometer and rotation vector, and a GPS fix each second on the connection for it. Noise, clock, delay and where it sits: options.phone (srf-simulator's
// sensors/phone_imu.hpp).
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <random>
#include <string>

#include "android_srf/simulator/fake_phone.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_simulator/mounts/camera_mount.hpp"
#include "srf_simulator/sensors/phone_imu.hpp"
#include "srf_simulator/sim_plugin.hpp"

namespace android_srf::simulator {

struct SimulatedSensorServerOptions {
  srf_simulator::sensors::PhoneImuOptions phone = [] {
    srf_simulator::sensors::PhoneImuOptions o;
    o.rate = 200.0;  // the app's Sampling Rate 5000
    return o;
  }();
  // Where the simulation's origin lies: latitude, longitude (degrees), altitude (m). x is east, y north. Not a real place of anybody
  std::array<double, 3> gps_origin{45.0, 10.0, 100.0};
  double gps_error = 3.0;  // m: σ of the error, which wanders within about a minute (assumed: open sky). Twice as much upwards
  double compass_error = 0.17;  // rad: σ of the constant heading error of the rotation vector (assumed: 10° indoors)
};

class SimulatedSensorServer final : public srf_simulator::SimPlugin {
 public:
  explicit SimulatedSensorServer(SimulatedSensorServerOptions options = {});

  void initialize(srf_simulator::SimHost& host, srf_simulator::RobotSlot& robot) override;
  void shutdown() override { attach(nullptr); }
  void attach(srf_simulator::mounts::CameraMount* mount) { mount_ = mount; }  // before the simulation runs
  void step(double time);                                                    // each simulation step (initialize() sees to it)

  [[nodiscard]] std::int64_t port() const { return server_.port; }
  // What a perfect sensor would have sent, at its true time on the simulation clock (simulation thread)
  void set_truth_callback(std::function<void(const srf_engine::msgs::Imu&)> callback) { truth_ = std::move(callback); }

 private:
  // One of the two connections: the sensors, the GPS
  struct Line {
    bool connected = false;
    int visits = 0;  // the newest connection gets the data: one that was cut may still be ending
    std::string outbox;
  };
  void talk(const FakePhone::Connection& connection, Line& line);  // the connection's thread
  void send(Line& line, const std::string& bytes);
  [[nodiscard]] std::string fix(double phone_time);

  SimulatedSensorServerOptions options_;
  srf_simulator::sensors::PhoneImu imu_;
  srf_simulator::mounts::CameraMount* mount_ = nullptr;
  srf_engine::msgs::Quaternion heading_;  // the compass error. The world's x is east, y north
  std::function<void(const srf_engine::msgs::Imu&)> truth_;
  std::mt19937 gps_random_;
  std::array<double, 3> gps_error_{};  // m, now: east, north, up
  double gps_next_ = 0.0;              // s, the phone's clock
  std::mutex mutex_;
  std::condition_variable news_;
  Line sensors_;      // (mutex_)
  Line gps_;          // (mutex_)
  FakePhone server_;  // last: its threads use the rest
};

}  // namespace android_srf::simulator
