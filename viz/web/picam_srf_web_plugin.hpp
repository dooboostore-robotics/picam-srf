#pragma once

#include <string>

#include "srf_viz/web/viz_web_plugins.hpp"

namespace picam_srf::viz {

// Raspberry Pi camera for the web viewer: the browser module /picam_srf.js (made from viz/web/front/index.ts; this repo's artifacts/viz/web,
// which configure() adds to the gateway's static folders). Main tab "Picam": the live picture and graphs. Right panel "Picam": the diagnostics status, then the
// settings (params/set). See README "Viewer plugins". Names other than the defaults reach the module as ?status= · ?node= · ?image=.
class PicamWebPlugin final : public srf_viz::web::VizWebPlugin {
 public:
  explicit PicamWebPlugin(const std::string& status_name = "Picam", const std::string& node = "picam",
                          const std::string& image_topic = "camera/image_raw/compressed");
  void configure(srf_viz::web::VizWebHost& host) override;
};

// Adds the plugin as "picam".
void register_web_plugin(srf_viz::web::VizWebPluginRegistry& registry, std::string status_name = "Picam", std::string node = "picam",
                         std::string image_topic = "camera/image_raw/compressed");

}  // namespace picam_srf::viz
