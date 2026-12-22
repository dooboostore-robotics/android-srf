#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>

#include "android_srf/clock_offset.hpp"
#include "android_srf/nodes/sensor_server/imu_assembler.hpp"
#include "android_srf/nodes/sensor_server/sensor_server_protocol.hpp"
#include "android_srf/web_socket_client.hpp"
#include "srf_engine/node.hpp"
#include "srf_engine/time/timer.hpp"

namespace android_srf {

// An Android phone that runs the SensorServer app, as a sensor of the robot (or of a hand-held camera).
// Publishes what is enabled — imu/data (Imu: gyroscope, acceleration with gravity, orientation), gps/fix (NavSatFix) — and its
// health on `diagnostics` (connected, imu_rate, gps_rate ("off" when switched off), orientation, bad_messages, sample_age,
// clock_offset, angular_speed, acceleration).
// Publishes no TF: the pose comes from whoever fuses the IMU (srf-localization's EkfNode).
//
// Parameters:
//   enable_imu true — switch at run time through <node>/set_parameters. Off: what comes is thrown away unread; the connection
//     stays, so that it is back at once
//   enable_gps false (tells where you are) — also at run time. The app turns the phone's GPS on for a connection of its own: off
//     closes it
//   diagnostics_period 1.0 s, data_timeout 1.0 s, diagnostics_name "Android" — also at run time
//   host "127.0.0.1" (USB: adb forward), port 8080, imu_topic "imu/data", imu_frame "imu_link", gps_topic "gps/fix",
//     gps_frame "gps" — read-only
class SensorServerNode final : public srf_engine::Node {
 public:
  explicit SensorServerNode(srf_engine::Context& context, std::string name = "sensor_server",
                            std::map<std::string, srf_engine::ParamValue> parameters = {});
  ~SensorServerNode() override;

 private:
  void read_messages();  // the client's thread, one connection
  void on_message(const std::string& message, sensor_server::ImuAssembler& assembler);
  void read_fixes();  // the GPS client's thread, one connection
  void switch_gps(bool on);
  void publish_diagnostics();

  srf_engine::Parameter<bool> enable_imu_;
  std::string imu_topic_;
  std::string imu_frame_;
  srf_engine::Parameter<bool> enable_gps_;
  std::string gps_topic_;
  std::string gps_frame_;
  std::atomic<bool> orientation_{true};  // ask for the rotation vector too; off when the phone has none
  ClockOffset clock_;                    // (the client's thread)
  ClockOffset gps_clock_;                // (the GPS client's thread)

  struct Counts {
    std::array<double, sensor_server::kSensors> at{-1.0, -1.0, -1.0};  // local time of the last reading, < 0 = none yet
    std::uint64_t imu = 0;
    std::uint64_t gps = 0;
    double gps_at = 0.0;                 // local time of the last fix (or of switching it on)
    std::uint64_t bad = 0;
    std::optional<double> clock_offset;  // s, published stamp - the phone's own
    double angular_speed = 0.0;  // rad/s
    double acceleration = 0.0;   // m/s²
  };
  std::mutex mutex_;
  Counts counts_;    // (mutex_)
  Counts reported_;  // (timer)
  double reported_at_ = 0.0;
  bool steady_ = false;  // data was coming in at the last report too
  std::string said_;     // the last status that was logged
  srf_engine::Parameter<double> data_timeout_;
  srf_engine::Parameter<std::string> diagnostics_name_;
  srf_engine::Timer diagnostics_timer_;
  WebSocketClient socket_;
  std::mutex gps_mutex_;        // one switch at a time
  WebSocketClient gps_socket_;  // (gps_mutex_ to start and stop) runs while enable_gps is on
};

}  // namespace android_srf
