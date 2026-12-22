#include "android_srf/nodes/sensor_server/sensor_server_protocol.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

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

std::optional<srf_engine::msgs::NavSatFix> parse_gps(std::string_view message) {
  using srf_engine::msgs::NavSatFix;
  const auto json = srf_engine::Json::parse(message);
  if (!json || !(*json)["latitude"].is_number() || !(*json)["longitude"].is_number()) return std::nullopt;
  const auto positive = [&json](const char* key) {  // 0 = Android has none
    const double value = (*json)[key].as_double();
    return std::isfinite(value) && value > 0.0 ? value : 0.0;
  };
  NavSatFix fix;
  fix.header.stamp = positive("elapsedRealtimeNanos") * 1e-9;
  fix.header.frame_id = "gps";
  fix.status.status = srf_engine::msgs::NavSatStatus::STATUS_FIX;
  fix.status.service = srf_engine::msgs::NavSatStatus::SERVICE_GPS;
  fix.latitude = (*json)["latitude"].as_double();
  fix.longitude = (*json)["longitude"].as_double();
  fix.altitude = (*json)["altitude"].is_number() ? (*json)["altitude"].as_double() : std::numeric_limits<double>::quiet_NaN();
  if (!(std::abs(fix.latitude) <= 90.0) || !(std::abs(fix.longitude) <= 180.0)) return std::nullopt;
  if (const double across = positive("accuracy") / 1.51; across > 0.0) {  // 68 % of a two-dimensional normal distribution lie within 1.51 σ
    const double up = positive("verticalAccuracyMeters");                 // and of a one-dimensional one within 1 σ
    fix.position_covariance[0] = fix.position_covariance[4] = across * across;
    fix.position_covariance[8] = up > 0.0 ? up * up : 4.0 * across * across;
    fix.position_covariance_type = NavSatFix::COVARIANCE_TYPE_APPROXIMATED;
  }
  return fix;
}

}  // namespace android_srf::sensor_server
