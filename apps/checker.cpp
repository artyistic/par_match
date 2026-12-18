#include "image.h"
#include "match.h"
#include "parallel.h"
#include "sequential.h"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <functional>
#include <map>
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
  std::string impl = "par";
  std::size_t procs = 0;              // 0 = Parlay's default (all hardware threads)
  std::size_t warmup = 1;             // untimed matcher calls before measuring
  std::size_t n = 5;                  // number of generated samples, each timed once
  std::uint64_t sample_bound = 1000;  // par_rec: stop sampling at tiles this small
};

// ---------------------------------------------------------------------------
// Implementations
// ---------------------------------------------------------------------------

using MatchFn = std::function<MatchResult(const Image &, const Image &)>;

struct Impl {
  MatchFn fn;
  bool parallel; // uses Parlay: honours -procs and reports worker count
  const char *desc;
};

// To add an implementation, add one entry here. The table is built from the
// parsed arguments, so an entry can pass extra settings (like sample_bound)
// to its matcher through a lambda.
std::map<std::string, Impl> make_impls(const Args &a) {
  return {
      {"seq_rec",
       {match_pruned_rec, false, "sequential pruned, recursive sampling"}},
      {"par",
       {par_no_rec_sample, true, "parallel pruned, single-level sampling"}},
      {"par_rec",
       {[sb = a.sample_bound](const Image &s, const Image &t) {
          return par_rec_sample(s, t, sb);
        },
        true, "parallel pruned, recursive sampling (uses -sample_bound)"}},
      {"par_bb",
       {[sb = a.sample_bound](const Image &s, const Image &t) {
          return par_branch_and_bound(s, t, sb);
        }, true,
        "parallel branch and bound with recursive sampling (uses -sample_bound)"}},
  };
}

void usage(const char *prog) {
  std::fprintf(stderr,
               "usage: %s -impl NAME [-procs P] [-warmup W] [-n N] "
               "[-sample_bound B]\n"
               "  -impl          matcher to run, one of:\n",
               prog);
  for (const auto &[name, impl] : make_impls(Args{})) {
    std::fprintf(stderr, "                   %-8s %s\n", name.c_str(),
                 impl.desc);
  }
  std::fprintf(
      stderr,
      "  -procs         Parlay worker count, parallel impls only (default: all "
      "cores)\n"
      "  -warmup        untimed matcher calls before measuring (default 1)\n"
      "  -n             number of template samples, each timed once (default "
      "5)\n"
      "  -sample_bound  : stop sampling when a tile has at most "
      "this many positions (default 1000)\n");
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
      else if (flag == "-sample_bound")
        a.sample_bound = std::stoull(val);
      else
        return std::nullopt; // unknown flag
    } catch (const std::exception &) {
      return std::nullopt; // value wasn't a number
    }
  }
  if (make_impls(a).count(a.impl) == 0)
    return std::nullopt; // unknown implementation
  if (a.n == 0)
    return std::nullopt;
  return a;
}

// ---------------------------------------------------------------------------
// Checking
// ---------------------------------------------------------------------------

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
  const auto impls = make_impls(args);
  const Impl &impl = impls.at(args.impl);

  // Parlay reads PARLAY_NUM_THREADS when its scheduler first starts, so this
  // must happen before any Parlay code runs.
  if (impl.parallel && args.procs > 0) {
    setenv("PARLAY_NUM_THREADS", std::to_string(args.procs).c_str(), 1);
  }
  if (!impl.parallel && args.procs > 0) {
    std::fprintf(stderr, "note: -procs is ignored for -impl %s\n",
                 args.impl.c_str());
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

  std::printf("impl=%s", args.impl.c_str());
  if (impl.parallel)
    std::printf(" workers=%zu", par_num_workers());
  if (args.impl == "par_rec")
    std::printf(" sample_bound=%llu",
                static_cast<unsigned long long>(args.sample_bound));
  std::printf(" n=%zu warmup=%zu image=%zux%zu\n", args.n, args.warmup, src.w,
              src.h);
  std::fflush(stdout);

  // Warm-up: untimed calls on the first sample.
  for (std::size_t r = 0; r < args.warmup; r++) {
    impl.fn(src, samples[0].templ);
  }

  // Timed: each sample matched once; print its time as soon as it finishes.
  using Clock = std::chrono::steady_clock;
  std::vector<double> times_ms;
  std::vector<double> pcts;
  times_ms.reserve(samples.size());
  pcts.reserve(samples.size());
  std::size_t failures = 0;

  for (std::size_t i = 0; i < samples.size(); i++) {
    const Sample &s = samples[i];

    auto t0 = Clock::now();
    MatchResult m = impl.fn(src, s.templ);
    auto t1 = Clock::now();

    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    times_ms.push_back(ms);
    double pct = calculate_pct(src, s.templ, m.pxl_cnt);
    pcts.push_back(pct);

    bool ok = check_result(src, s, m);
    if (!ok)
      failures++;

    std::printf("sample %3zu (%zux%zu): %10.3f ms  %s\n", i, s.truth.w,
                s.truth.h, ms, ok ? "ok" : "MISMATCH");
    std::printf("percentage=%.2f%%\n", pct);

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
  double mean_pct =
      std::accumulate(pcts.begin(), pcts.end(), 0.0) / pcts.size();
  std::printf("min %.3f ms | max %.3f ms | mean %.3f ms\n", min_t, max_t,
              mean_t);
  std::printf("mean work %.2f%% of exhaustive\n", mean_pct);
  std::printf("check: %zu/%zu passed\n", samples.size() - failures,
              samples.size());
  return failures == 0 ? 0 : 1;
}