#pragma once
// android-srf 기능 (터미널): diagnostics 의 "Android" 항목을 지켜보고, 경로 "android" 로 AndroidPage, 메인 메뉴 한 줄.
// status_name = 노드의 진단 이름, node = 켜고 끌 노드 이름, menu_key = 탭의 이름 (다른 탭과 달라야 한다).
#include <memory>
#include <string>

#include "srf_viz/tui/plugin.hpp"

namespace srf_viz::core {
class DeviceStatus;
}

namespace android_srf::viz {

class AndroidTuiPlugin final : public srf_viz::tui::Plugin {
 public:
  explicit AndroidTuiPlugin(std::string status_name = "Android", std::string node = "sensor_server", std::string menu_key = "x");
  ~AndroidTuiPlugin() override;
  [[nodiscard]] srf_viz::tui::PluginInfo info() const override { return {"android", "Android"}; }
  void install(srf_viz::tui::App& app) override;

 private:
  std::string status_name_;
  std::string node_;
  std::string menu_key_;
  std::unique_ptr<srf_viz::core::DeviceStatus> status_;
};

}  // namespace android_srf::viz
