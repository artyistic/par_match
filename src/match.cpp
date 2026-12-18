#include "match.h"
#include "image.h"
#include <cassert>
#include <cinttypes>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <tuple>

void print_match(const MatchResult &m) {
  std::printf("Match(x=%zu, y=%zu, pixel_counted=%" PRIu64 ", cost=%" PRIu64
              ")\n",
              m.x, m.y, m.pxl_cnt, m.cost);
}

bool better(const MatchResult &a, const MatchResult &b) {
  if (a.cost != b.cost)
    return a.cost < b.cost;
  if (a.y != b.y)
    return a.y < b.y;
  return a.x < b.x;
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

// Evaluates an evenly spaced 2D grid of candidate positions, pruning with the
// smaller of `bound` and the best cost found so far.
// `range` is the region of top-left positions to sample (x, y offset; w, h
// counts), and must lie within the valid positions: x + w <= src.w - templ.w +
// 1, and likewise for y. `frac` is the fraction of positions to sample, in (0,
// 1]; frac = 1 visits every position. `bound` must be an achieved cost (or the
// maximum, for no initial pruning).
MatchResult grid_points(const Image &src, const Image &templ, Rect range,
                        double frac, std::uint64_t bound) {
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

  MatchResult res;

  for (auto y = range.y; y < range.y + range.h; y += step_y) {
    for (auto x = range.x; x < range.x + range.w; x += step_x) {
      // Prune with whichever is tighter: the bound passed in, or our own best.
      const auto prune_at = std::min(bound, res.cost);
      auto [curr_sad, pxl_cnt] = sad_pruned(src, templ, x, y, prune_at);
      res.pxl_cnt += pxl_cnt;
      if (curr_sad < res.cost) {
        res.x = x;
        res.y = y;
        res.cost = curr_sad;
      }
    }
  }
  return res;
}
