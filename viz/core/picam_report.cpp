#include "core/picam_report.hpp"

#include <string>
#include <utility>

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
    if (const std::string rate = get(stream.rate); rate != "off" && rate != "-") rates += (rates.empty() ? "" : " · ") + std::string(stream.label) + " " + rate;
  }
  const auto row = [&lines](std::string label, std::string value, Tone tone = Tone::Normal) {
    lines.push_back({.text = std::move(label), .tone = tone, .bold = tone != Tone::Dim, .value = std::move(value)});
  };
  lines.push_back({.text = "카메라", .bold = true, .figure = srf_viz::core::Wave{fps_}, .value = get("camera_fps") + " fps", .note = get("camera")});
  row("보내는 장수", rates.empty() ? "-" : rates + " 장/s");
  const std::string dropped = get("dropped_frames"), late = get("late_frames");
  const auto clean = [](const std::string& count) { return count == "0" || count == "-"; };
  row("빠진 장", dropped + " · 늦어 버린 장 " + late, clean(dropped) && clean(late) ? Tone::Good : Tone::Warn);
  row("노출", get("exposure_ms") + " ms · 게인 " + get("analogue_gain"));
  row("영상 나이", get("image_age") + " s · 연결 " + get("connected"), Tone::Dim);
  return lines;
}

std::string value(const srf_engine::msgs::DiagnosticStatus& status, const char* key, const char* fallback) {
  return srf_viz::core::DeviceStatus::value(status, key, fallback);
}

std::string trouble(const std::optional<srf_engine::msgs::DiagnosticStatus>& status, const std::string& name, const std::string& node) {
  if (!status) return name + " 값이 오지 않는다 — 고른 로봇에 " + node + " 노드가 켜져 있는지 본다";
  const auto get = [&status](const char* key) { return srf_viz::core::DeviceStatus::value(*status, key); };
  if (get("connected") != "true") return name + " 연결 안 됨 — " + status->message;
  for (const auto& stream : kStreams)
    if (get(stream.rate) != "off") return status->level > 0 ? status->message : "";
  return "영상이 꺼져 있다 — 오른쪽 Picam 패널의 jpeg 단추로 켠다";
}

}  // namespace picam_srf::viz
