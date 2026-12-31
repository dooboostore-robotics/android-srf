#include "tui/android_page.hpp"

#include <utility>

#include "core/android_report.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/parameter_rpc.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/core/models/diagnostics/device_status.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/menus/toggle_item.hpp"

namespace android_srf::viz {

using namespace srf_engine::msgs::rcl_interfaces;

AndroidPage::AndroidPage(const srf_viz::core::DeviceStatus& status, srf_viz::tui::App& app, std::string node)
    : Menu("Android", Place::Main), status_(status), app_(app), node_(std::move(node)) {
  int key = 0;
  for (const auto& stream : kStreams) {
    const auto on = [this, stream] {  // 상태는 다음 diagnostics (약 1 초) 에 돌아온다
      const auto now = status_.current();
      const std::string rate = now ? srf_viz::core::DeviceStatus::value(*now, stream.rate, "off") : "off";
      return rate != "off";
    };
    add<srf_viz::tui::ToggleItem>(std::to_string(++key), srf_viz::i18n::tr_later(stream.label), on, [this, stream](bool next) { enable(stream.parameter, srf_viz::tr(stream.label), next); });
  }
}

void AndroidPage::enable(const std::string& parameter, const std::string& label, bool on) {
  SetParametersRequest request;
  request.parameters.push_back({parameter, srf_engine::parameter_value_message(on)});
  const std::string what = on ? srf_viz::i18n::text("android-srf.android.on_3", label.c_str()) : srf_viz::i18n::text("android-srf.android.off_2", label.c_str());
  app_.ui().run(what, app_.services().call_service<SetParametersRequest, SetParametersResponse>(node_ + "/set_parameters", std::move(request)), lifetime_.guard(),
                [this, what](const SetParametersResponse& response) {
                  if (response.results.empty() || response.results[0].successful) return;
                  app_.ui().toast(srf_viz::i18n::text("android-srf.android.failed", what.c_str(), response.results[0].reason.c_str()), srf_viz::core::Tone::Error);
                });
}

srf_viz::tui::Lines AndroidPage::center_lines() {
  const auto status = status_.current();
  if (!status) return {{status_.name() + srf_viz::tr("android-srf.android.no_data_not_in_diagnostics"), srf_viz::core::Tone::Dim}};
  return AndroidReport(*status).lines();
}

}  // namespace android_srf::viz
