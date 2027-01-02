#include "picam_srf_web_plugin.hpp"

#include <cctype>
#include <cstdio>
#include <memory>

namespace picam_srf::viz {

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

std::string module_path(const std::string& status_name, const std::string& node, const std::string& image_topic) {
  std::string query;
  const auto add = [&query](const char* key, const std::string& value, const char* usual) {
    if (value != usual) query += (query.empty() ? "?" : "&") + (key + ("=" + escape(value)));
  };
  add("status", status_name, "Picam");
  add("node", node, "picam");
  add("image", image_topic, "camera/image_raw/compressed");
  return "/picam_srf.js" + query;
}

}  // namespace

PicamWebPlugin::PicamWebPlugin(const std::string& status_name, const std::string& node, const std::string& image_topic)
    : VizWebPlugin({"picam", "Picam", module_path(status_name, node, image_topic)}) {}

void PicamWebPlugin::configure(srf_viz::web::VizWebHost& host) {
  host.add_www(PICAM_SRF_VIZ_WEB_WWW);
  host.add_lang(PICAM_SRF_LANG);
}

void register_web_plugin(srf_viz::web::VizWebPluginRegistry& registry, std::string status_name, std::string node, std::string image_topic) {
  registry.add("picam", [status_name, node, image_topic] { return std::make_unique<PicamWebPlugin>(status_name, node, image_topic); });
}

}  // namespace picam_srf::viz
