#include "image.h"
#include "match.h"
#include <cstddef>
#include <parlay/parallel.h>
#include <parlay/primitives.h>
#include <parlay/sequence.h>

int min_element(std::vector<int> nums) {
  auto result = parlay::min_element(nums);
  auto it = result.base();
  return *it;
}
std::size_t par_num_workers() { return parlay::num_workers(); };

MatchResult par_match(const Image &src, const Image &templ) {
  auto c = (src.w - templ.w + 1);
  auto r = (src.h - templ.h + 1);
  auto size = c * r;
  // auto pts = grid_points(src, templ, {0, 0, r, c}, 0.01);
  // auto best_cost = std::ranges::min_element(pts, {}, &MatchResult::cost)->cost;
  auto f = [&src, &templ, &c](std::size_t i) {
    return sad(src, templ, i % c, i / c);
  };
  auto scores = parlay::tabulate(size, f, 0);
  auto it = parlay::min_element(scores);
  auto idx = it - scores.begin();

  return MatchResult{idx % c, idx / c, *it};
}