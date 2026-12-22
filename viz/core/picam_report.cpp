#include "core/picam_report.hpp"

#include <cstddef>
#include <string>

#include "srf_viz/core/models/diagnostics/device_status.hpp"
#include "srf_viz/core/models/diagnostics/diagnostics_row.hpp"

namespace picam_srf::viz {

using srf_viz::core::Tone;

namespace {
std::string row(const std::string& label) {
  std::string out = label;
  // 한글 한 자 = 두 칸 (UTF-8 3바이트) — 칸 맞춤
  int width = 0;
  for (std::size_t i = 0; i < label.size(); ++i) {
    const auto c = static_cast<unsigned char>(label[i]);
    if ((c & 0xC0) == 0x80) continue;
    width += c >= 0xE0 ? 2 : 1;
  }
  for (; width < 13; ++width) out += ' ';
  return out;
}
}  // namespace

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
  lines.push_back({row("카메라") + get("camera") + " · " + get("camera_fps") + " fps", Tone::Normal, true});
  lines.push_back({row("보내는 장수") + (rates.empty() ? "-" : rates + " 장/s"), Tone::Normal, true});
  const std::string dropped = get("dropped_frames"), late = get("late_frames");
  const auto clean = [](const std::string& count) { return count == "0" || count == "-"; };
  lines.push_back({row("빠진 장") + dropped + " · 늦어 버린 장 " + late, clean(dropped) && clean(late) ? Tone::Good : Tone::Warn, true});
  lines.push_back({row("노출") + get("exposure_ms") + " ms · 게인 " + get("analogue_gain"), Tone::Normal, true});
  lines.push_back({row("영상 나이") + get("image_age") + " s · 연결 " + get("connected"), Tone::Dim});
  return lines;
}

}  // namespace picam_srf::viz
