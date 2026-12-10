#pragma once
#include <cstddef>
#include <cstdint>
#include "image.h"
#include <cstdio>


struct MatchResult {
  std::size_t x = 0;
  std::size_t y = 0;
  std::uint64_t cost = 0;
};

void print_match(const MatchResult &m);

// starting at (x, y), sad computes the absolute diff of each pixels in src and templ
// returns the sum of absolute difference
std::uint64_t sad(const Image& src, const Image& templ, std::size_t x, std::size_t y);

std::uint64_t sad_pruned(const Image& src, const Image& templ, std::size_t x, std::size_t y, const std::uint64_t curr_min);