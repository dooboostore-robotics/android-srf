#include "tui/android_page.hpp"

#include <utility>

#include "core/android_report.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/parameter_rpc.hpp"
#include "srf_viz/core/models/diagnostics/device_status.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/menus/toggle_item.hpp"

namespace android_srf::viz {

using namespace srf_engine::msgs::rcl_interfaces;

AndroidPage::AndroidPage(const srf_viz::core::DeviceStatus& status, srf_viz::tui::App& app, std::string node)
    : Menu("Android", Place::Main), status_(status), app_(app), node_(std::move(node)) {
  const auto on = [this] {  // 상태는 다음 diagnostics (약 1 초) 에 돌아온다
    const auto now = status_.current();
    return now && srf_viz::core::DeviceStatus::value(*now, "imu_rate", "off") != "off";
  };
  add<srf_viz::tui::ToggleItem>("1", "IMU", on, [this](bool next) { enable_imu(next); });
}

void AndroidPage::enable_imu(bool on) {
  SetParametersRequest request;
  request.parameters.push_back({"enable_imu", srf_engine::parameter_value_message(on)});
  const std::string what = on ? "IMU 켜기" : "IMU 끄기";
  app_.ui().run(what, app_.bus().call<SetParametersRequest, SetParametersResponse>(node_ + "/set_parameters", std::move(request)), lifetime_.guard(),
                [this, what](const SetParametersResponse& response) {
                  if (response.results.empty() || response.results[0].successful) return;
                  app_.ui().toast(what + " 실패: " + response.results[0].reason, srf_viz::core::Tone::Error);
                });
}

srf_viz::tui::Lines AndroidPage::center_lines() {
  const auto status = status_.current();
  if (!status) return {{status_.name() + ": 데이터 없음 (3 초 동안 diagnostics 에 없다)", srf_viz::core::Tone::Dim}};
  return AndroidReport(*status).lines();
}

}  // namespace android_srf::viz
