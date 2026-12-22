#pragma once

#include <string>

#include "srf_viz/web/viz_web_plugins.hpp"

namespace picam_srf::viz {

// Raspberry Pi camera panel for the web viewer: the browser module /plugins/picam.js (this repo's viz/web/www, which
// configure() adds to the gateway's static folders) shows the camera's diagnostics status — level, message, camera, fps,
// images per second of each topic, dropped images, exposure, image age (diagnostics is forwarded by the gateway by default) —
// and one on/off button per topic, which sets the node's enable_* parameter (params/set).
// The picture itself is on the Camera tab of realsense-srf's web plugin: see README "Viewer plugins".
// Names other than the defaults reach the module as ?status= · ?node=.
class PicamWebPlugin final : public srf_viz::web::VizWebPlugin {
 public:
  explicit PicamWebPlugin(const std::string& status_name = "Picam", const std::string& node = "picam");
  void configure(srf_viz::web::VizWebHost& host) override;
};

// Adds the plugin as "picam".
void register_web_plugin(srf_viz::web::VizWebPluginRegistry& registry, std::string status_name = "Picam", std::string node = "picam");

}  // namespace picam_srf::viz
