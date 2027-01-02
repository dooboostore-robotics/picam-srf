#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>  // jpeglib.h needs size_t and FILE declared first

#include <jpeglib.h>

#include <vector>

#include "picam_srf/hardware/picam_base_hardware.hpp"

namespace test_images {

// Left half red, right half blue; the rows end in green padding that must never show up in a picture.
inline picam_srf::PicamImage red_blue(std::uint32_t width, std::uint32_t height, std::uint32_t padding, double stamp = 0.0) {
  picam_srf::PicamImage image;
  image.width = width, image.height = height, image.step = width * 3 + padding, image.stamp = stamp;
  for (std::uint32_t y = 0; y < height; ++y) {
    for (std::uint32_t x = 0; x < width; ++x) {
      const bool left = x < width / 2;
      for (const int value : {left ? 255 : 0, 0, left ? 0 : 255}) image.data.push_back(static_cast<std::uint8_t>(value));
    }
    for (std::uint32_t i = 0; i < padding; ++i) image.data.push_back(i % 3 == 1 ? 255 : 0);
  }
  return image;
}

struct Rgb {
  std::uint32_t width = 0, height = 0;
  std::vector<std::uint8_t> data;
  [[nodiscard]] const std::uint8_t* at(std::uint32_t x, std::uint32_t y) const { return data.data() + (static_cast<std::size_t>(y) * width + x) * 3; }
};

inline Rgb decode(const std::vector<std::uint8_t>& jpeg) {
  jpeg_decompress_struct d{};
  jpeg_error_mgr error{};
  d.err = jpeg_std_error(&error);  // ends the test program on a broken JPEG
  jpeg_create_decompress(&d);
  jpeg_mem_src(&d, jpeg.data(), static_cast<unsigned long>(jpeg.size()));
  jpeg_read_header(&d, TRUE);
  d.out_color_space = JCS_RGB;
  jpeg_start_decompress(&d);
  Rgb out{d.output_width, d.output_height, std::vector<std::uint8_t>(static_cast<std::size_t>(d.output_width) * d.output_height * 3)};
  while (d.output_scanline < d.output_height) {
    JSAMPROW row = out.data.data() + static_cast<std::size_t>(d.output_scanline) * out.width * 3;
    jpeg_read_scanlines(&d, &row, 1);
  }
  jpeg_finish_decompress(&d);
  jpeg_destroy_decompress(&d);
  return out;
}

// The picture red_blue() draws, as good as JPEG keeps it (a block's width away from the edge between the colors)
inline bool is_red_blue(const Rgb& rgb) {
  if (rgb.data.empty()) return false;
  for (std::uint32_t y = 0; y < rgb.height; ++y) {
    const auto* left = rgb.at(0, y);
    const auto* right = rgb.at(rgb.width - 1, y);
    if (left[0] < 200 || left[1] > 60 || left[2] > 60 || right[0] > 60 || right[1] > 60 || right[2] < 200) return false;
  }
  return true;
}

}  // namespace test_images
