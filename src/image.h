#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// represents the template rectangle
// (x, y) is the 2d coord of the left corner
// w * h is the dim
struct Rect {
  std::size_t x = 0;
  std::size_t y = 0;
  std::size_t w = 0;
  std::size_t h = 0;
};

// Image represented by
// w * h: the dim
// pixels: a grey 8 bit row major flat vector
struct Image {
  std::size_t w = 0;
  std::size_t h = 0;
  std::vector<std::uint8_t> pixels;
};

std::optional<Image> load_img(const std::string& path);
// bool write_img(const std::string, Image &);
Image cut_template(const Image& src, Rect r);