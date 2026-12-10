#include <cassert>
#include <cstddef>
#include <cstdint>
#include "image.h"
#include "match.h"
#include <cinttypes>
#include <cstdio>

void print_match(const MatchResult &m) {
  std::printf("Match(x=%zu, y=%zu, cost=%" PRIu64 ")\n", m.x, m.y, m.cost);
}

std::uint64_t sad(const Image& src, const Image& templ, std::size_t x, std::size_t y) {
  const auto w = templ.w;
  const auto h = templ.h;

  std::uint64_t total = 0;
  // asserts for debug sanity checks, sad will not handle bounds checking
  assert(x + w <= src.w && y + h <= src.h);

  for (std::size_t row = 0; row < h; row++) {
    auto src_start = src.w * (y + row) + x;
    auto templ_start = row * w;
    // add rows up
    for (std::size_t col = 0; col < w; col++) {
      total += std::abs(src.pixels[src_start + col] - templ.pixels[templ_start + col]);
    }
  }
  return total;
}

std::uint64_t sad_pruned
  (const Image& src, const Image& templ, std::size_t x, std::size_t y, const std::uint64_t curr_min) {
  const auto w = templ.w;
  const auto h = templ.h;

  std::uint64_t total = 0;
  // asserts for debug sanity checks, sad will not handle bounds checking
  assert(x + w <= src.w && y + h <= src.h);

  for (std::size_t row = 0; row < h; row++) {
    auto src_start = src.w * (y + row) + x;
    auto templ_start = row * w;
    // add rows up
    for (std::size_t col = 0; col < w; col++) {
      total += std::abs(src.pixels[src_start + col] - templ.pixels[templ_start + col]);
      if (total > curr_min) return total; // pruning the search
    }
  }
  return total;
}