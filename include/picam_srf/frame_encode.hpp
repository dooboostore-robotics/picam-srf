#pragma once

#include <cstdint>
#include <vector>

namespace picam_srf {

// RGB8 (rows `stride` bytes apart) → JPEG, quality 1..100. Empty when the size and the stride do not fit.
[[nodiscard]] std::vector<std::uint8_t> encode_jpeg_rgb(const std::uint8_t* rgb, int width, int height, int stride, int quality);

}  // namespace picam_srf
