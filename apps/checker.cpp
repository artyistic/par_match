#include "image.h"
#include "match.h"
#include "sequential.h"
#include "parallel.h"
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

struct Sample {
  Image templ;
  Rect truth;
};

// by default min = 1 and max = 0 means full range
struct Range {
  std::size_t min = 1;
  std::size_t max = 0;
};

struct GenOpts {
  Range w_range;
  Range h_range;
  std::size_t n = 1; // number of samples
  std::size_t seed = 42;
};

void print_rect(const Rect &r) {
  std::printf("Rect(x=%zu, y=%zu, w=%zu, h=%zu)\n", r.x, r.y, r.w, r.h);
}

std::vector<Sample> gen_templates(const Image &src, GenOpts opts) {
  if (opts.w_range.max == 0)
    opts.w_range.max = src.w;
  if (opts.h_range.max == 0)
    opts.h_range.max = src.h;

  assert(opts.w_range.min >= 1 && opts.w_range.min <= opts.w_range.max &&
         opts.w_range.max <= src.w);
  assert(opts.h_range.min >= 1 && opts.h_range.min <= opts.h_range.max &&
         opts.h_range.max <= src.h);

  using Dist = std::uniform_int_distribution<std::size_t>;

  // set seed
  std::mt19937_64 rng(opts.seed);
  Dist w_distrib(opts.w_range.min, opts.w_range.max);
  Dist h_distrib(opts.h_range.min, opts.h_range.max);
  Dist x_distrib;
  Dist y_distrib;
  std::vector<Sample> out;
  out.reserve(opts.n);

  for (std::size_t i = 0; i < opts.n; i++) {
    std::size_t w = w_distrib(rng);
    std::size_t h = h_distrib(rng);
    std::size_t x = x_distrib(rng, Dist::param_type(0, src.w - w));
    std::size_t y = y_distrib(rng, Dist::param_type(0, src.h - h));
    Rect t = {x, y, w, h};
    Sample s = {cut_template(src, t), t};
    out.push_back(std::move(s));
  }

  return out;
}

int main(int argc, char** argv) {
  // Usage: checker [n]   (n = number of samples, default 5)
  std::size_t n = 5;
  if (argc > 1) {
    try {
      n = std::stoul(argv[1]);
    } catch (const std::exception &) {
      std::fprintf(stderr, "usage: %s [num_samples]\n", argv[0]);
      return 1;
    }
  }

  std::string path = "./imgs/grey/artemis.jpg";
  auto loaded = load_img(path);
  if (!loaded) {
    std::fprintf(stderr, "can't load %s\n", path.c_str());
    return 1;
  }
  Image src = std::move(*loaded);

  GenOpts medium = {
    {100, 200},
    {100, 200},
    n,
  };

  std::vector<Sample> samples = gen_templates(src, medium);

  std::size_t mismatches = 0;

  for (std::size_t i = 0; i < samples.size(); i++) {
    auto truth = samples[i].truth;
    auto parGuess = par_match(src, samples[i].templ);
    bool same = truth.x == parGuess.x && truth.y == parGuess.y && 0 == parGuess.cost;

    std::printf("image %zu: ", i);
    if (!same) {
      std::printf("MISMATCH\n");
      std::printf("truth is: ");
      print_rect(samples[i].truth);
      std::printf("\tpar result: ");
      print_match(parGuess);
      mismatches++;
    } else {
      std::printf("passed\n");
    }
  }
    std::printf("check done: %zu/%zu matched\n", samples.size() - mismatches, samples.size());
  return mismatches == 0 ? 0 : 1;
}