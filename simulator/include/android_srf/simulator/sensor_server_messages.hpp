#pragma once
// What the SensorServer app sends for one reading (its wiki: "Using Multiple Sensors On Single Websocket Connection")
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>

namespace android_srf::simulator::sensor_server {

// timestamp: ns, the phone's clock
inline std::string reading(const std::string& type, std::int64_t timestamp, const std::string& values) {
  return "{\"values\":[" + values + "],\"timestamp\":" + std::to_string(timestamp) + ",\"accuracy\":3,\"type\":\"android.sensor." + type + "\"}";
}

// What it sends for a fix. timestamp: ns, the phone's clock. place: latitude, longitude (degrees), altitude (m). accuracy: m,
// what 68 % of the fixes keep, across and up
inline std::string fix(std::int64_t timestamp, const std::array<double, 3>& place, const std::array<double, 2>& accuracy) {
  char text[400];
  std::snprintf(text, sizeof(text),
                "{\"longitude\":%.9f,\"latitude\":%.9f,\"altitude\":%.3f,\"bearing\":0.0,\"accuracy\":%.3f,\"speed\":0.0,\"time\":1700000000000,"
                "\"lastKnowLocation\":false,\"verticalAccuracyMeters\":%.3f,\"elapsedRealtimeNanos\":%lld}",
                place[1], place[0], place[2], accuracy[0], accuracy[1], static_cast<long long>(timestamp));
  return text;
}

}  // namespace android_srf::simulator::sensor_server
