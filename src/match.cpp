#include "match.h"
#include "image.h"
#include <cassert>
#include <cinttypes>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

void print_match(const MatchResult &m) {
  std::printf(
      "Match(x=%zu, y=%zu, percentage_pixel_counted=%.2f%%, cost=%" PRIu64
      ")\n",
      m.x, m.y, m.pct_compared, m.cost);
}

std::uint64_t sad(const Image &src, const Image &templ, std::size_t x,
                  std::size_t y) {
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
      total += std::abs(src.pixels[src_start + col] -
                        templ.pixels[templ_start + col]);
    }
  }
  return total;
}

std::tuple<std::uint64_t, std::uint64_t>
sad_pruned(const Image &src, const Image &templ, std::size_t x, std::size_t y,
           const std::uint64_t curr_min) {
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
      total += std::abs(src.pixels[src_start + col] -
                        templ.pixels[templ_start + col]);
      if (total > curr_min)
        return {total, row * w + col + 1}; // pruning the search
    }
  }
  return {total, w * h};
}

// Evaluates the exact SAD at an evenly spaced 2D grid of candidate positions.
// `range` is the region of top-left positions to sample (x, y offset; w, h
// counts), and must lie within the valid positions: x + w <= src.w - templ.w +
// 1, and likewise for y. `frac` is the fraction of positions to sample, in (0,
// 1].
std::vector<MatchResult> grid_points(const Image &src, const Image &templ,
                                     Rect range, double frac) {
  assert(frac > 0 && frac <= 1);
  assert(range.w >= 1 && range.h >= 1);
  assert(range.x + range.w <= src.w - templ.w + 1);
  assert(range.y + range.h <= src.h - templ.h + 1);

  // Sample sqrt(frac) of the columns and sqrt(frac) of the rows: about frac of
  // all positions, spread evenly in 2D so samples can't line up in stripes.
  const double side = std::sqrt(frac);
  const auto count_w = std::max<std::size_t>(
      1, static_cast<std::size_t>(std::ceil(range.w * side)));
  const auto count_h = std::max<std::size_t>(
      1, static_cast<std::size_t>(std::ceil(range.h * side)));

  // count <= range size, so each step is at least 1.
  const auto step_x = range.w / count_w;
  const auto step_y = range.h / count_h;

  std::vector<MatchResult> pts;
  pts.reserve((count_w + 1) * (count_h + 1)); // rounding can add one row/column

  for (auto y = range.y; y < range.y + range.h; y += step_y) {
    for (auto x = range.x; x < range.x + range.w; x += step_x) {
      pts.push_back({x, y, sad(src, templ, x, y)});
    }
  }
  return pts;
}