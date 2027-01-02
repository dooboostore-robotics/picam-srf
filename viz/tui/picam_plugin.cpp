#include "tui/picam_plugin.hpp"

#include <utility>

#include "tui/picam_page.hpp"
#include "srf_viz/core/models/diagnostics/device_status.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/menus/go_menu.hpp"

namespace picam_srf::viz {

PicamTuiPlugin::PicamTuiPlugin(std::string status_name, std::string node, std::string menu_key)
    : status_name_(std::move(status_name)), node_(std::move(node)), menu_key_(std::move(menu_key)) {}
PicamTuiPlugin::~PicamTuiPlugin() = default;

void PicamTuiPlugin::install(srf_viz::tui::App& app) {
  app.add_lang(PICAM_SRF_LANG);
  status_ = std::make_unique<srf_viz::core::DeviceStatus>(app.store(), status_name_);
  const srf_viz::core::DeviceStatus& status = *status_;
  app.navigator().route("picam", [&status, &app, node = node_](const srf_viz::core::Params&) { return std::make_unique<PicamPage>(status, app, node); });
  app.window().main_menu().add<srf_viz::tui::GoMenu>(menu_key_, "Picam", app.window(), [&app] { return app.navigator().make("picam"); });
}

}  // namespace picam_srf::viz
