#include "image.h"
#include "match.h"
#include "parallel.h"
#include "sequential.h"
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <utility>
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

  std::mt19937_64 rng(opts.seed);
  Dist w_distrib(opts.w_range.min, opts.w_range.max);
  Dist h_distrib(opts.h_range.min, opts.h_range.max);
  Dist pos_distrib;
  std::vector<Sample> out;
  out.reserve(opts.n);

  for (std::size_t i = 0; i < opts.n; i++) {
    std::size_t w = w_distrib(rng);
    std::size_t h = h_distrib(rng);
    std::size_t x = pos_distrib(rng, Dist::param_type(0, src.w - w));
    std::size_t y = pos_distrib(rng, Dist::param_type(0, src.h - h));
    Rect t = {x, y, w, h};
    Sample s = {cut_template(src, t), t};
    out.push_back(std::move(s));
  }

  return out;
}

int main(void) {
  std::string path = "./imgs/grey/artemis.jpg";
  auto loaded = load_img(path);
  if (!loaded) {
    std::fprintf(stderr, "can't load %s\n", path.c_str());
    return 1;
  }
  Image src = std::move(*loaded);

  GenOpts medium = {{50, 80}, {50, 80}, 5};

  std::vector<Sample> testImgs = gen_templates(src, medium);
  // std::vector<Sample> testImgs;
  // testImgs.insert(testImgs.begin(), Sample{
  //   cut_template(src, Rect{100, 1100, 200, 100}),
  //   Rect{100, 1000, 200, 100}
  // });
  for (std::size_t i = 0; i < testImgs.size(); i++) {
    std::string out_path = "./imgs/test/test_" + std::to_string(i) + ".png";
    write_png(testImgs[i].templ, out_path);
    auto seqGuess = match(src, testImgs[i].templ);
    auto parGuess = par_rec_sample(src, testImgs[i].templ, 1000); //1000 hardcoded
    std::printf("image %zu: \n", i);
    std::printf("truth is: ");
    print_rect(testImgs[i].truth);
    std::printf("\tseq result: ");
    print_match(seqGuess);
    std::printf("\tpar result: ");
    print_match(parGuess);
  }
  std::printf("done!\n");
}