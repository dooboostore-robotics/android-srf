#pragma once

#include <string>

#include "srf_viz/web/viz_web_plugins.hpp"

namespace android_srf::viz {

// Android panel for the web viewer: the browser module /plugins/android.js (this repo's viz/web/www, which
// configure() adds to the gateway's static folders) shows the phone's diagnostics status — level, message,
// IMU rate, orientation, turning speed, acceleration, bad messages, sample age (diagnostics is forwarded by the gateway
// by default) — and an on/off button for the IMU, which sets the node's enable_imu parameter (params/set).
// Names other than the defaults reach the module as ?status= · ?node=.
class AndroidWebPlugin final : public srf_viz::web::VizWebPlugin {
 public:
  explicit AndroidWebPlugin(const std::string& status_name = "Android", const std::string& node = "sensor_server");
  void configure(srf_viz::web::VizWebHost& host) override;
};

// Adds the plugin as "android".
void register_web_plugin(srf_viz::web::VizWebPluginRegistry& registry, std::string status_name = "Android", std::string node = "sensor_server");

}  // namespace android_srf::viz
