#include "tui/android_plugin.hpp"

#include <utility>

#include "tui/android_page.hpp"
#include "srf_viz/core/models/diagnostics/device_status.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/menus/go_menu.hpp"

namespace android_srf::viz {

AndroidTuiPlugin::AndroidTuiPlugin(std::string status_name, std::string node, std::string menu_key)
    : status_name_(std::move(status_name)), node_(std::move(node)), menu_key_(std::move(menu_key)) {}
AndroidTuiPlugin::~AndroidTuiPlugin() = default;

void AndroidTuiPlugin::install(srf_viz::tui::App& app) {
  app.add_lang(ANDROID_SRF_LANG);
  status_ = std::make_unique<srf_viz::core::DeviceStatus>(app.store(), status_name_);
  const srf_viz::core::DeviceStatus& status = *status_;
  app.navigator().route("android", [&status, &app, node = node_](const srf_viz::core::Params&) { return std::make_unique<AndroidPage>(status, app, node); });
  app.window().main_menu().add<srf_viz::tui::GoMenu>(menu_key_, "Android", app.window(), [&app] { return app.navigator().make("android"); });
}

}  // namespace android_srf::viz
