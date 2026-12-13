#include "image.h"
#include "match.h"
#include "parallel.h"
#include "sequential.h"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <numeric>
#include <optional>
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

double calculate_pct(const Image &src, const Image &templ,
                     std::uint64_t pxl_cnt) {
  const auto rows = src.h - templ.h + 1;
  const auto cols = src.w - templ.w + 1;
  const double exhaustive =
      static_cast<double>(rows) * cols * templ.w * templ.h;
  return 100.0 * static_cast<double>(pxl_cnt) / exhaustive;
}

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

// ---------------------------------------------------------------------------
// Command-line arguments
// ---------------------------------------------------------------------------

struct Args {
  std::string impl = "par"; // "seq" or "par"
  std::size_t procs = 0;    // 0 = Parlay's default (all hardware threads)
  std::size_t warmup = 1;   // untimed matcher calls before measuring
  std::size_t n = 5;        // number of generated samples, each timed once
};

void usage(const char *prog) {
  std::fprintf(
      stderr,
      "usage: %s -impl seq|par [-procs P] [-warmup W] [-n N]\n"
      "  -impl    matcher to run (seq or par)\n"
      "  -procs   Parlay worker count, par only (default: all cores)\n"
      "  -warmup  untimed matcher calls before measuring (default 1)\n"
      "  -n       number of template samples, each timed once (default 5)\n",
      prog);
}

std::optional<Args> parse_args(int argc, char **argv) {
  Args a;
  for (int i = 1; i < argc; i++) {
    std::string flag = argv[i];
    if (i + 1 >= argc)
      return std::nullopt; // every flag needs a value
    std::string val = argv[++i];
    try {
      if (flag == "-impl")
        a.impl = val;
      else if (flag == "-procs")
        a.procs = std::stoul(val);
      else if (flag == "-warmup")
        a.warmup = std::stoul(val);
      else if (flag == "-n")
        a.n = std::stoul(val);
      else
        return std::nullopt; // unknown flag
    } catch (const std::exception &) {
      return std::nullopt; // value wasn't a number
    }
  }
  if (a.impl != "seq" && a.impl != "par")
    return std::nullopt;
  if (a.n == 0)
    return std::nullopt;
  return a;
}

// ---------------------------------------------------------------------------
// Checking
// ---------------------------------------------------------------------------

using MatchFn = MatchResult (*)(const Image &, const Image &);

// For exact crops: cost must be 0, and the position must be the truth or an
// earlier (in row-major scan order) position that also has cost 0 (a tie).
bool check_result(const Image &src, const Sample &s, const MatchResult &m) {
  if (m.cost != 0)
    return false;
  if (m.x == s.truth.x && m.y == s.truth.y)
    return true;
  bool earlier = m.y < s.truth.y || (m.y == s.truth.y && m.x < s.truth.x);
  return earlier && sad(src, s.templ, m.x, m.y) == 0;
}

int main(int argc, char **argv) {
  auto parsed = parse_args(argc, argv);
  if (!parsed) {
    usage(argv[0]);
    return 1;
  }
  Args args = *parsed;

  // Parlay reads PARLAY_NUM_THREADS when its scheduler first starts, so this
  // must happen before any Parlay code runs.
  if (args.impl == "par" && args.procs > 0) {
    setenv("PARLAY_NUM_THREADS", std::to_string(args.procs).c_str(), 1);
  }
  if (args.impl == "seq" && args.procs > 0) {
    std::fprintf(stderr, "note: -procs is ignored for -impl seq\n");
  }

  std::string path = "./imgs/grey/artemis.jpg";
  auto loaded = load_img(path);
  if (!loaded) {
    std::fprintf(stderr, "can't load %s\n", path.c_str());
    return 1;
  }
  Image src = std::move(*loaded);

  GenOpts opts = {
      .w_range = {100, 100},
      .h_range = {100, 100},
      .n = args.n,
  };
  std::vector<Sample> samples = gen_templates(src, opts);

  MatchFn fn = (args.impl == "seq") ? match_pruned : par_match;

  std::printf("impl=%s", args.impl.c_str());
  if (args.impl == "par")
    std::printf(" workers=%zu", par_num_workers());
  std::printf(" n=%zu warmup=%zu image=%zux%zu\n", args.n, args.warmup, src.w,
              src.h);
  std::fflush(stdout);

  // Warm-up: untimed calls on the first sample.
  for (std::size_t r = 0; r < args.warmup; r++) {
    fn(src, samples[0].templ);
  }

  // Timed: each sample matched once; print its time as soon as it finishes.
  using Clock = std::chrono::steady_clock;
  std::vector<double> times_ms;
  times_ms.reserve(samples.size());
  std::size_t failures = 0;

  for (std::size_t i = 0; i < samples.size(); i++) {
    const Sample &s = samples[i];

    auto t0 = Clock::now();
    MatchResult m = fn(src, s.templ);
    auto t1 = Clock::now();

    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    times_ms.push_back(ms);

    bool ok = check_result(src, s, m);
    if (!ok)
      failures++;

    std::printf("sample %3zu (%zux%zu): %10.3f ms  %s\n", i, s.truth.w,
                s.truth.h, ms, ok ? "ok" : "MISMATCH");

    std::printf("percentage=%.2f%%\n", calculate_pct(src, s.templ, m.pxl_cnt));
    print_match(m);
    if (!ok) {
      std::printf("\ttruth:  ");
      print_rect(s.truth);
      std::printf("\tresult: ");
      print_match(m);
    }
    std::fflush(stdout); // show progress immediately, even when piped to a file
  }

  // Summary.
  double min_t = *std::min_element(times_ms.begin(), times_ms.end());
  double max_t = *std::max_element(times_ms.begin(), times_ms.end());
  double mean_t =
      std::accumulate(times_ms.begin(), times_ms.end(), 0.0) / times_ms.size();
  std::printf("min %.3f ms | max %.3f ms | mean %.3f ms\n", min_t, max_t,
              mean_t);
  std::printf("check: %zu/%zu passed\n", samples.size() - failures,
              samples.size());
  return failures == 0 ? 0 : 1;
}
