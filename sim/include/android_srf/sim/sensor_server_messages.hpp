#pragma once
// What the SensorServer app sends for one reading (its wiki: "Using Multiple Sensors On Single Websocket Connection")
#include <cstdint>
#include <string>

namespace android_srf::sim::sensor_server {

// timestamp: ns, the phone's clock
inline std::string reading(const std::string& type, std::int64_t timestamp, const std::string& values) {
  return "{\"values\":[" + values + "],\"timestamp\":" + std::to_string(timestamp) + ",\"accuracy\":3,\"type\":\"android.sensor." + type + "\"}";
}

}  // namespace android_srf::sim::sensor_server
