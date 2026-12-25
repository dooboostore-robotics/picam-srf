#include "core/picam_report.hpp"

#include <string>
#include <utility>

#include "srf_viz/core/i18n.hpp"
#include "srf_viz/core/models/diagnostics/device_status.hpp"
#include "srf_viz/core/models/diagnostics/diagnostics_row.hpp"

namespace picam_srf::viz {

using srf_viz::core::Tone;

srf_viz::core::Lines PicamReport::lines() const {
  const auto& status = status_;
  srf_viz::core::Lines lines;
  lines.push_back({status.name + "  " + (status.message.empty() ? std::string("-") : status.message),
                   srf_viz::core::DiagnosticsRow::level_tone(status.level), true});
  lines.push_back({""});
  const auto get = [&status](const char* key) { return srf_viz::core::DeviceStatus::value(status, key); };
  std::string rates;  // 켠 것만
  for (const auto& stream : kStreams) {
    if (const std::string rate = get(stream.rate); rate != "off" && rate != "-") rates += (rates.empty() ? "" : " · ") + std::string(srf_viz::tr(stream.label)) + " " + rate;
  }
  const auto row = [&lines](std::string label, std::string value, Tone tone = Tone::Normal) {
    lines.push_back({.text = std::move(label), .tone = tone, .bold = tone != Tone::Dim, .value = std::move(value)});
  };
  lines.push_back({.text = srf_viz::tr("picam-srf.common.camera"), .bold = true, .figure = srf_viz::core::Wave{fps_}, .value = get("camera_fps") + " fps", .note = get("camera")});
  row(srf_viz::tr("picam-srf.common.sent"), rates.empty() ? "-" : rates + " fps");
  const std::string dropped = get("dropped_frames"), late = get("late_frames");
  const auto clean = [](const std::string& count) { return count == "0" || count == "-"; };
  row(srf_viz::tr("picam-srf.common.dropped"), srf_viz::i18n::text("picam-srf.common.late", dropped.c_str(), late.c_str()), clean(dropped) && clean(late) ? Tone::Good : Tone::Warn);
  row(srf_viz::tr("picam-srf.common.exposure"), srf_viz::i18n::text("picam-srf.common.ms_gain", get("exposure_ms").c_str(), get("analogue_gain").c_str()));
  row(srf_viz::tr("picam-srf.common.image_age"), srf_viz::i18n::text("picam-srf.common.s_connected", get("image_age").c_str(), get("connected").c_str()), Tone::Dim);
  return lines;
}

std::string value(const srf_engine::msgs::DiagnosticStatus& status, const char* key, const char* fallback) {
  return srf_viz::core::DeviceStatus::value(status, key, fallback);
}

std::string trouble(const std::optional<srf_engine::msgs::DiagnosticStatus>& status, const std::string& name, const std::string& node) {
  if (!status) return srf_viz::i18n::text("picam-srf.common.sends_no_values_check_that", name.c_str(), node.c_str());
  const auto get = [&status](const char* key) { return srf_viz::core::DeviceStatus::value(*status, key); };
  if (get("connected") != "true") return srf_viz::i18n::text("picam-srf.common.is_not_connected", name.c_str(), status->message.c_str());
  for (const auto& stream : kStreams)
    if (get(stream.rate) != "off") return status->level > 0 ? status->message : "";
  return srf_viz::tr("picam-srf.common.the_picture_is_off_turn");
}

}  // namespace picam_srf::viz
