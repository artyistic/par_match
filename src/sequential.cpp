#include "image.h"
#include "match.h"
#include <cstddef>
#include <cstdint>

MatchResult match(const Image& src, const Image& templ) {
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

MatchResult match_pruned(const Image& src, const Image& templ) {
  std::uint64_t best_cost = std::numeric_limits<std::uint64_t>::max();
  MatchResult res;

  // nested look to slide over source image
  for (std::size_t row = 0; row < src.h - templ.h + 1; row++) {
    // std::printf("row: %zu\n", row);
    for (std::size_t col = 0; col < src.w - templ.w + 1; col++) {
      auto curr_sad = sad_pruned(src, templ, col, row, best_cost);
      if (curr_sad < best_cost) {
        best_cost = curr_sad;
        res = {col, row, best_cost};
      }
    }
  }
  return res;
}