#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

// The messages of the SensorServer app (JSON over WebSocket: README and wiki of github.com/umer0586/SensorServer).
// Pure functions. Whatever comes from the phone is checked.
namespace android_srf::sensor_server {

enum class Sensor { Gyroscope, Accelerometer, RotationVector };
inline constexpr std::size_t kSensors = 3;

// One reading, in the units and axes of Android's SensorEvent
struct Reading {
  Sensor sensor = Sensor::Gyroscope;
  double stamp = 0.0;              // the phone's clock: s since it started
  std::array<double, 4> values{};  // gyroscope: x y z (rad/s), accelerometer: x y z (m/s², with gravity), rotation vector: x y z w
};

// The path to connect to: all sensors on one connection, percent-encoded
[[nodiscard]] std::string path(bool orientation);

// nullopt = not a reading of one of the sensors above, or numbers that cannot be. A rotation vector may have 3 values
// (Android before 4.3: w is computed), 4, or 5 (the heading accuracy is left out).
[[nodiscard]] std::optional<Reading> parse(std::string_view message);

}  // namespace android_srf::sensor_server
