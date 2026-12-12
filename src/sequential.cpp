#include "image.h"
#include "match.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>

MatchResult match(const Image &src, const Image &templ) {
  std::uint64_t best_cost = std::numeric_limits<std::uint64_t>::max();
  MatchResult res;

  // nested look to slide over source image
  for (std::size_t row = 0; row < src.h - templ.h + 1; row++) {
    for (std::size_t col = 0; col < src.w - templ.w + 1; col++) {
      auto curr_sad = sad(src, templ, col, row);
      if (curr_sad < best_cost) {
        best_cost = curr_sad;
        res = {col, row, best_cost};
      }
    }
  }
  return res;
}

MatchResult match_pruned(const Image &src, const Image &templ) {
  std::uint64_t best_cost = std::numeric_limits<std::uint64_t>::max();
  MatchResult res;
  std::uint64_t total_pixels_cnt = 0;

  // number of valid top-left positions in each direction
  const auto rows = src.h - templ.h + 1;
  const auto cols = src.w - templ.w + 1;

  auto pts = grid_points(src, templ, {0, 0, rows, cols}, 0.01);
  best_cost = std::ranges::min_element(pts, {}, &MatchResult::cost)->cost;

  // slide the template over every valid position, row-major
  for (std::size_t y = 0; y < rows; y++) {
    for (std::size_t x = 0; x < cols; x++) {
      auto [curr_sad, pxl_cnt] = sad_pruned(src, templ, x, y, best_cost);
      total_pixels_cnt += pxl_cnt;
      if (curr_sad < best_cost) {
        best_cost = curr_sad;
        res.x = x;
        res.y = y;
        res.cost = best_cost;
      }
    }
  }

  // percentage of the exhaustive search's pixel comparisons actually done
  const double exhaustive =
      static_cast<double>(rows) * cols * templ.w * templ.h;
  res.pct_compared = 100.0 * static_cast<double>(total_pixels_cnt) / exhaustive;
  return res;
}