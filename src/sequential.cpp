#include "image.h"
#include "match.h"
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
  // number of valid top-left positions in each direction
  const auto rows = src.h - templ.h + 1;
  const auto cols = src.w - templ.w + 1;

  auto all = Rect{0, 0, cols, rows};

  auto ms = grid_points(src, templ, all, 0.01,
                        std::numeric_limits<std::uint64_t>::max());
  auto res = grid_points(src, templ, all, 1.0, ms.cost);
  res.cost += ms.cost;
  return res;
}