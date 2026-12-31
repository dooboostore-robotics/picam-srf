#pragma once
// Picam 진단 항목 → 화면 줄: 카메라가 내는 fps · 토픽마다 초당 장수 · 빠진 장 · 노출 · 게인 · 영상 나이.
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "srf_engine/msgs.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/core/presentation/line.hpp"

namespace picam_srf::viz {

// 켜고 끌 수 있는 토픽: 진단 값 (초당 장수, 끄면 "off") · 노드 파라미터 · 이름
struct Stream {
  const char* rate;
  const char* parameter;
  const char* label;
  const char* panel;    // 오른쪽 패널의 이름
  std::uint32_t color;  // 초당 횟수 그래프의 선 (0xRRGGBB)
};
inline constexpr std::array<Stream, 2> kStreams{{{"compressed_rate", "enable_compressed", "JPEG", "jpeg", 0xf0b35a},
                                                 {"raw_rate", "enable_raw", srf_viz::i18n::tr_later("picam-srf.picam_report.raw"), srf_viz::i18n::tr_later("picam-srf.picam_report.raw"), 0xf0b35a}}};

class PicamReport {
 public:
  // fps = 카메라 초당 장수의 최근 기록 (DeviceStatus::history("camera_fps"))
  PicamReport(srf_engine::msgs::DiagnosticStatus status, std::vector<double> fps) : status_(std::move(status)), fps_(std::move(fps)) {}
  // 첫 줄 = 이름 · 메시지 (수준 색), 그다음 값 줄들
  [[nodiscard]] srf_viz::core::Lines lines() const;

 private:
  srf_engine::msgs::DiagnosticStatus status_;
  std::vector<double> fps_;
};

// 진단 값 하나 (없으면 fallback). Qt 가 쓴다: device_status.hpp 는 Qt 의 emit 매크로와 부딪쳐서 거기서 못 읽는다
[[nodiscard]] std::string value(const srf_engine::msgs::DiagnosticStatus& status, const char* key, const char* fallback = "-");

// 메인 탭 가운데의 글: 영상이 왜 없고 무엇을 하면 되는지 (웹의 PicamPlugin.ts trouble 과 같은 글). 아무 일 없으면 빈 글. status = 3 초 안에 온 것
[[nodiscard]] std::string trouble(const std::optional<srf_engine::msgs::DiagnosticStatus>& status, const std::string& name, const std::string& node);

}  // namespace picam_srf::viz
