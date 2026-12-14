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
  res.pxl_cnt += ms.pxl_cnt;
  return res;
}

// Phase 1, sequential: recursively samples the range and returns the best
// sample found anywhere in it, with pxl_cnt summing all sampling work.
// Deterministic, so it matches the parallel rec_sampling exactly.
MatchResult rec_sampling_seq(const Image &src, const Image &templ, Rect range,
                             std::uint64_t bound) {
  // Always sample this range, pruning with the best bound known so far.
  MatchResult best = grid_points(src, templ, range, 0.01, bound);

  // Base case: small range, or too narrow to split into four.
  if (range.w * range.h <= 1000 || range.w < 2 || range.h < 2) {
    return best;
  }

  const auto child_bound = std::min(bound, best.cost);
  std::uint64_t total_work = best.pxl_cnt;

  for (const Rect &q : split_quadrants(range)) {
    MatchResult r = rec_sampling_seq(src, templ, q, child_bound);
    total_work += r.pxl_cnt;
    if (better(r, best))
      best = r;
  }

  best.pxl_cnt = total_work;
  return best;
}

// Sequential pruned search with recursive sampling for the starting bound.
MatchResult match_pruned_rec(const Image &src, const Image &templ) {
  const auto rows = src.h - templ.h + 1;
  const auto cols = src.w - templ.w + 1;
  const Rect all = {0, 0, cols, rows};

  // Phase 1: recursive sampling for the bound.
  MatchResult seed = rec_sampling_seq(
      src, templ, all, std::numeric_limits<std::uint64_t>::max());

  // Phase 2: full pruned search over every position.
  MatchResult res = grid_points(src, templ, all, 1.0, seed.cost);
  res.pxl_cnt += seed.pxl_cnt;
  return res;
}