#pragma once
// A simulated Android phone that runs the SensorServer app, fixed to a robot of srf-simulator. It has no node of its own:
// the real SensorServerNode connects to its WebSocket server, so protocol, clock and reconnects are the real ones.
//   sim::SimulatedSensorServer phone;           // must outlive the Simulator
//   simulator.add_plugin(phone);                // or attach(): needs the robot's CameraMount (its true pose)
//   SensorServerNode node(context, "sensor_server", {{"port", phone.port()}});
// Gyroscope, accelerometer and rotation vector. Noise, clock, delay and where it sits: options.phone (srf-simulator's
// sensors/phone_imu.hpp).
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>

#include "android_srf/sim/fake_phone.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_simulator/mounts/camera_mount.hpp"
#include "srf_simulator/sensors/phone_imu.hpp"
#include "srf_simulator/sim_plugin.hpp"

namespace android_srf::sim {

struct SimulatedSensorServerOptions {
  srf_simulator::sensors::PhoneImuOptions phone = [] {
    srf_simulator::sensors::PhoneImuOptions o;
    o.rate = 200.0;  // the app's Sampling Rate 5000
    return o;
  }();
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
  void talk(const FakePhone::Connection& connection);  // the server's thread

  srf_simulator::sensors::PhoneImu imu_;
  srf_simulator::mounts::CameraMount* mount_ = nullptr;
  srf_engine::msgs::Quaternion heading_;  // the compass error. The world's x is east, y north
  std::function<void(const srf_engine::msgs::Imu&)> truth_;
  std::mutex mutex_;
  std::condition_variable news_;
  bool connected_ = false;  // (mutex_)
  std::string outbox_;      // (mutex_)
  FakePhone server_;        // last: its thread uses the rest
};

}  // namespace android_srf::sim
