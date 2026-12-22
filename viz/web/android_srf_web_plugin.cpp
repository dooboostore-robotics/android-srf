#include "android_srf_web_plugin.hpp"

#include <cctype>
#include <cstdio>
#include <memory>
#include <utility>

#include "srf_engine/net/net_protocol.hpp"
#include "srf_engine/topic.hpp"

namespace android_srf::viz {

namespace {

std::string escape(const std::string& text) {
  std::string out;
  for (const unsigned char c : text) {
    char escaped[4];
    std::snprintf(escaped, sizeof(escaped), "%%%02X", c);
    out += std::isalnum(c) != 0 || c == '/' || c == '_' || c == '-' ? std::string(1, static_cast<char>(c)) : std::string(escaped);
  }
  return out;
}

std::string module_path(const std::string& status_name, const std::string& node, const std::string& imu_topic, const std::string& gps_topic) {
  std::string query;
  const auto add = [&query](const char* key, const std::string& value, const char* usual) {
    if (value != usual) query += (query.empty() ? "?" : "&") + (key + ("=" + escape(value)));
  };
  add("status", status_name, "Android");
  add("node", node, "sensor_server");
  add("imu", imu_topic, "imu/data");
  add("gps", gps_topic, "gps/fix");
  return "/plugins/android.js" + query;
}

}  // namespace

AndroidWebPlugin::AndroidWebPlugin(const std::string& status_name, const std::string& node, std::string imu_topic, std::string gps_topic)
    : VizWebPlugin({"android", "Android", module_path(status_name, node, imu_topic, gps_topic)}), imu_topic_(std::move(imu_topic)), gps_topic_(std::move(gps_topic)) {}

void AndroidWebPlugin::configure(srf_viz::web::VizWebHost& host) {
  host.add_www(ANDROID_SRF_VIZ_WEB_WWW);
  host.add_topic({imu_topic_, srf_engine::net::Kind::Imu, srf_engine::QOS_SENSOR_DATA});  // the graphs
  host.add_topic({gps_topic_, srf_engine::net::Kind::NavSatFix, srf_engine::QOS_SENSOR_DATA});
}

void register_web_plugin(srf_viz::web::VizWebPluginRegistry& registry, std::string status_name, std::string node, std::string imu_topic, std::string gps_topic) {
  registry.add("android", [status_name, node, imu_topic, gps_topic] { return std::make_unique<AndroidWebPlugin>(status_name, node, imu_topic, gps_topic); });
}

}  // namespace android_srf::viz
