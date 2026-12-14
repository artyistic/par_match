
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "image.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

const int GREY_SCALE_COMP = 1;

std::array<Rect, 4> split_quadrants(const Rect &range) {
  assert(range.w >= 2 && range.h >= 2);

  const auto mid_w = range.w / 2;
  const auto mid_h = range.h / 2;

  return {{
      {range.x, range.y, mid_w, mid_h},                   // top-left
      {range.x + mid_w, range.y, range.w - mid_w, mid_h}, // top-right
      {range.x, range.y + mid_h, mid_w, range.h - mid_h}, // bottom-left
      {range.x + mid_w, range.y + mid_h, range.w - mid_w,
       range.h - mid_h}, // bottom-right
  }};
}

std::size_t safe_mul(int x, int y) { return static_cast<std::size_t>(x) * y; }

// for greyscale now
bool write_png(const Image &img, const std::string &path) {
  return stbi_write_png(path.c_str(), static_cast<int>(img.w),
                        static_cast<int>(img.h), GREY_SCALE_COMP,
                        img.pixels.data(), safe_mul(img.w, GREY_SCALE_COMP));
}

std::optional<Image> load_img(const std::string &path) {
  int w, h, channels;

  // loading image with stb
  // stbi_load gives data of y scanlines with x pixels, passing 1 to ensure only
  // one component is returned for each pixel
  unsigned char *data =
      stbi_load(path.c_str(), &w, &h, &channels, GREY_SCALE_COMP);

  // failure if data is NULL
  if (data == nullptr) {
    // std::string err_msg =
    //     std::format("failed to load image with path {}\n reason: {}\n", path,
    //                 stbi_failure_reason());
    // std::cerr << err_msg;
    return std::nullopt;
  }

  // load the struct
  // avoid overflowing
  Image result = {static_cast<size_t>(w), static_cast<size_t>(h),
                  std::vector<std::uint8_t>(data, data + safe_mul(w, h))};

  stbi_image_free(data); // immediately free memory alloc'd by stb
  return result;
}

Image cut_template(const Image &src, Rect r) {
  if (r.w == 0 || r.h == 0 || r.x + r.w > src.w || r.y + r.h > src.h) {
    std::fprintf(stderr,
                 "cut_template: region (x=%zu, y=%zu, w=%zu, h=%zu) "
                 "does not fit in %zux%zu image\n",
                 r.x, r.y, r.w, r.h, src.w, src.h);
    std::exit(1);
  }

  // struct Image template;
  Image temp = {r.w, r.h, std::vector<std::uint8_t>()};
  temp.pixels.reserve(safe_mul(r.w, r.h));

  // start copying
  // auto start = safe_mul(src.w, r.y) + r.x;
  // adding row by row of data into the template image's data vector
  for (std::size_t row = 0; row < r.h; row++) {
    std::size_t start = safe_mul(src.w, r.y + row) + r.x;
    std::size_t end = start + r.w;
    temp.pixels.insert(temp.pixels.end(), src.pixels.begin() + start,
                       src.pixels.begin() + end);
  }
  return temp;
}