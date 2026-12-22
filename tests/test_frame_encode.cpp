#include "picam_srf/frame_encode.hpp"

#include "test_framework.hpp"
#include "test_images.hpp"

using picam_srf::encode_jpeg_rgb;

SRF_TEST(frame_encode_keeps_size_and_colors) {
  const auto image = test_images::red_blue(64, 48, 0);
  const auto rgb = test_images::decode(encode_jpeg_rgb(image.data.data(), 64, 48, static_cast<int>(image.step), 70));
  CHECK_EQ(64U, rgb.width);
  CHECK_EQ(48U, rgb.height);
  CHECK(test_images::is_red_blue(rgb));  // red and blue not swapped
}

SRF_TEST(frame_encode_skips_the_padding_at_the_end_of_the_rows) {  // camera rows are longer than the picture is wide
  const auto image = test_images::red_blue(60, 50, 76);
  const auto rgb = test_images::decode(encode_jpeg_rgb(image.data.data(), 60, 50, static_cast<int>(image.step), 70));
  CHECK_EQ(60U, rgb.width);
  CHECK(test_images::is_red_blue(rgb));
}

SRF_TEST(frame_encode_refuses_sizes_that_do_not_fit) {
  const auto image = test_images::red_blue(8, 8, 0);
  CHECK(encode_jpeg_rgb(image.data.data(), 8, 8, 8 * 3 - 1, 70).empty());
  CHECK(encode_jpeg_rgb(image.data.data(), 0, 8, 24, 70).empty());
  CHECK(encode_jpeg_rgb(nullptr, 8, 8, 24, 70).empty());
}
