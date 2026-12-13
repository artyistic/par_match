#include "image.h"
#include "match.h"
#include <cstddef>
#include <parlay/parallel.h>
#include <parlay/primitives.h>
#include <parlay/sequence.h>

std::size_t par_num_workers() { return parlay::num_workers(); };
// One candidate's result, as reduced: cost, flat index within the range, pixels
// compared.
struct Candidate {
  std::uint64_t cost = std::numeric_limits<std::uint64_t>::max();
  std::size_t idx = std::numeric_limits<std::size_t>::max();
  std::uint64_t pxl_cnt = 0;
};

// Keeps the smaller cost, breaking ties by the smaller index (scan order),
// and sums pixel counts. Lexicographic min is associative, so reduce may
// group elements in any order and still match the sequential tie-break.
auto candidate_monoid = parlay::binary_op(
    [](const Candidate &a, const Candidate &b) {
      bool a_wins = a.cost < b.cost || (a.cost == b.cost && a.idx < b.idx);
      const Candidate &best = a_wins ? a : b;
      return Candidate{best.cost, best.idx, a.pxl_cnt + b.pxl_cnt};
    },
    Candidate{}); // identity: max cost, max index, 0 pixels

MatchResult rec_par_match(const Image &src, const Image &templ, Rect range) {
  const auto w = range.w;
  const auto r = range.h;
  const auto size = w * r;

  // Seed the bound from a grid of exact costs within this range.
  auto ms = grid_points(src, templ, {range.x, range.y, w, r}, 0.01,
                        std::numeric_limits<std::uint64_t>::max());

  auto f = [&](std::size_t i) {
    const std::size_t x = range.x + i % w;
    const std::size_t y = range.y + i / w;
    auto [curr_sad, pxl_cnt] = sad_pruned(src, templ, x, y, ms.cost);
    return Candidate{curr_sad, i, pxl_cnt};
  };
  auto results = parlay::tabulate(size, f, 0);
  Candidate best = parlay::reduce(results, candidate_monoid);

  return MatchResult{range.x + best.idx % w, range.y + best.idx / w,
                     best.cost, best.pxl_cnt};
}

MatchResult par_match(const Image &src, const Image &templ) {
  return rec_par_match(src, templ,
                       {0, 0, src.w - templ.w + 1, src.h - templ.h + 1});
}