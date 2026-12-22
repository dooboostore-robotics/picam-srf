#pragma once
// Picam 진단 항목 → 화면 줄: 카메라가 내는 fps · 토픽마다 초당 장수 · 빠진 장 · 노출 · 게인 · 영상 나이.
#include <array>
#include <utility>

#include "srf_engine/msgs.hpp"
#include "srf_viz/core/presentation/line.hpp"

namespace picam_srf::viz {

// 켜고 끌 수 있는 토픽: 진단 값 (초당 장수, 끄면 "off") · 노드 파라미터 · 이름
struct Stream {
  const char* rate;
  const char* parameter;
  const char* label;
};
inline constexpr std::array<Stream, 2> kStreams{{{"compressed_rate", "enable_compressed", "JPEG"}, {"raw_rate", "enable_raw", "원본"}}};

class PicamReport {
 public:
  explicit PicamReport(srf_engine::msgs::DiagnosticStatus status) : status_(std::move(status)) {}
  // 첫 줄 = 이름 · 메시지 (수준 색), 그다음 값 줄들
  [[nodiscard]] srf_viz::core::Lines lines() const;

 private:
  srf_engine::msgs::DiagnosticStatus status_;
};

}  // namespace picam_srf::viz
