#pragma once

#include <string>

#include "srf_viz/web/viz_web_plugins.hpp"

namespace android_srf::viz {

// Android for the web viewer: the browser module /android_srf.js (made from viz/web/front/index.ts; this repo's artifacts/viz/web, which
// configure() adds to the gateway's static folders). Main tab "Android": live graphs and attitude. Right panel "Android": the diagnostics status, then the settings
// (params/set). See README "Viewer plugins". The topics are forwarded to the browser. Names other than the defaults reach the module as
// ?status= · ?node= · ?imu= · ?gps=.
class AndroidWebPlugin final : public srf_viz::web::VizWebPlugin {
 public:
  explicit AndroidWebPlugin(const std::string& status_name = "Android", const std::string& node = "sensor_server",
                           std::string imu_topic = "imu/data", std::string gps_topic = "gps/fix");
  void configure(srf_viz::web::VizWebHost& host) override;

 private:
  std::string imu_topic_;
  std::string gps_topic_;
};

// Adds the plugin as "android".
void register_web_plugin(srf_viz::web::VizWebPluginRegistry& registry, std::string status_name = "Android", std::string node = "sensor_server",
                         std::string imu_topic = "imu/data", std::string gps_topic = "gps/fix");

}  // namespace android_srf::viz
