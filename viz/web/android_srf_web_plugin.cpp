#include "android_srf_web_plugin.hpp"

#include <cctype>
#include <cstdio>
#include <memory>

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

std::string module_path(const std::string& status_name, const std::string& node) {
  std::string query;
  if (status_name != "Android") query = "?status=" + escape(status_name);
  if (node != "sensor_server") query += (query.empty() ? "?" : "&") + ("node=" + escape(node));
  return "/plugins/android.js" + query;
}

}  // namespace

AndroidWebPlugin::AndroidWebPlugin(const std::string& status_name, const std::string& node)
    : VizWebPlugin({"android", "Android", module_path(status_name, node)}) {}

void AndroidWebPlugin::configure(srf_viz::web::VizWebHost& host) {
  host.add_www(ANDROID_SRF_VIZ_WEB_WWW);
}

void register_web_plugin(srf_viz::web::VizWebPluginRegistry& registry, std::string status_name, std::string node) {
  registry.add("android", [status_name, node] { return std::make_unique<AndroidWebPlugin>(status_name, node); });
}

}  // namespace android_srf::viz
