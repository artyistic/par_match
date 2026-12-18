#pragma once
#include "image.h"
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>

struct MatchResult {
  std::size_t x = 0;
  std::size_t y = 0;
  std::uint64_t cost = std::numeric_limits<std::uint64_t>::max();
  std::uint64_t pxl_cnt = 0;
};

void print_match(const MatchResult &m);

bool better(const MatchResult &a, const MatchResult &b);

// starting at (x, y), sad computes the absolute diff of each pixels in src and
// templ returns the sum of absolute difference
std::uint64_t sad(const Image &src, const Image &templ, std::size_t x,
                  std::size_t y);

std::tuple<uint64_t, uint64_t> sad_pruned(const Image &src, const Image &templ,
                                          std::size_t x, std::size_t y,
                                          const std::uint64_t curr_min);

MatchResult grid_points(const Image &src, const Image &templ, Rect range,
                        std::double_t frac, std::uint64_t bound);

MatchResult grid_points_shared(const Image &src, const Image &templ, Rect range,
                        double frac, std::uint64_t bound,
                        std::atomic<std::uint64_t> *shared);