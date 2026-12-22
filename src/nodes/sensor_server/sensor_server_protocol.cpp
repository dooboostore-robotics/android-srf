#include "android_srf/nodes/sensor_server/sensor_server_protocol.hpp"

#include <algorithm>
#include <cmath>

#include "srf_engine/util/json.hpp"

namespace android_srf::sensor_server {

namespace {
constexpr std::array<const char*, kSensors> kTypes{"android.sensor.gyroscope", "android.sensor.accelerometer", "android.sensor.rotation_vector"};  // Sensor
constexpr double kLargest = 1e6;  // no such sensor reads more
}  // namespace

std::string path(bool orientation) {
  std::string types;
  for (std::size_t i = 0; i < (orientation ? kSensors : kSensors - 1); ++i) types += (i == 0 ? "%22" : "%2C%22") + std::string(kTypes[i]) + "%22";
  return "/sensors/connect?types=%5B" + types + "%5D";
}

std::optional<Reading> parse(std::string_view message) {
  const auto json = srf_engine::Json::parse(message);
  if (!json) return std::nullopt;
  const auto type = std::find(kTypes.begin(), kTypes.end(), (*json)["type"].as_string());
  if (type == kTypes.end()) return std::nullopt;
  Reading reading;
  reading.sensor = static_cast<Sensor>(type - kTypes.begin());
  reading.stamp = (*json)["timestamp"].as_double() * 1e-9;
  if (!(reading.stamp > 0.0)) return std::nullopt;
  const auto& values = (*json)["values"].as_array();
  if (values.size() < 3) return std::nullopt;
  const std::size_t count = reading.sensor == Sensor::RotationVector ? std::min<std::size_t>(values.size(), 4) : 3;
  for (std::size_t i = 0; i < count; ++i) {
    if (!values[i].is_number() || std::abs(values[i].as_double()) > kLargest) return std::nullopt;
    reading.values[i] = values[i].as_double();
  }
  if (reading.sensor != Sensor::RotationVector) return reading;
  auto& q = reading.values;
  const double axis = q[0] * q[0] + q[1] * q[1] + q[2] * q[2];
  if (count == 3) q[3] = std::sqrt(std::max(0.0, 1.0 - axis));
  const double length = std::sqrt(axis + q[3] * q[3]);
  if (std::abs(length - 1.0) > 0.01) return std::nullopt;  // not a rotation
  for (double& value : q) value /= length;
  return reading;
}

}  // namespace android_srf::sensor_server
