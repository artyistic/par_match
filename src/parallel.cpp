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

MatchResult rec_sampling(const Image &src, const Image &templ, Rect range,
                         std::uint64_t bound, std::uint64_t sample_bound) {
  const auto w = range.w;
  const auto h = range.h;
  MatchResult guess =
      grid_points(src, templ, {range.x, range.y, w, h}, 0.01, bound);

  // stop tiling
  if (range.w * range.h <= sample_bound || range.w < 2 || range.h < 2)
    return guess;

  const auto improved_bound = std::min(bound, guess.cost);

  auto quads = split_quadrants(range);

  auto results = parlay::tabulate(
      4,
      [&](std::size_t i) {
        return rec_sampling(src, templ, quads[i], improved_bound, sample_bound);
      },
      1);

  // return min of results
  auto total_work = guess.pxl_cnt;
  for (const auto &r : results) {
    total_work += r.pxl_cnt;
    if (better(r, guess))
      guess = r;
  }
  guess.pxl_cnt = total_work;
  return guess;
}


// Lowers `shared` to `value` if smaller; never raises it. Lock-free.
inline void write_min(std::atomic<std::uint64_t> &shared, std::uint64_t value) {
  std::uint64_t cur = shared.load(std::memory_order_relaxed);
  while (value < cur &&
         !shared.compare_exchange_weak(cur, value, std::memory_order_relaxed)) {
  }
}

// Lexicographic "a is better than b": lower cost, ties by scan order (y, then x).
// (Use your existing better() from match.h instead of this copy.)
static bool better_(const MatchResult &a, const MatchResult &b) {
  if (a.cost != b.cost) return a.cost < b.cost;
  if (a.y != b.y) return a.y < b.y;
  return a.x < b.x;
}

MatchResult grid_points_par(const Image &src, const Image &templ, Rect range,
                            double frac, std::uint64_t bound,
                            std::atomic<std::uint64_t> *shared = nullptr) {
  assert(frac > 0 && frac <= 1);
  assert(range.w >= 1 && range.h >= 1);
  assert(range.x + range.w <= src.w - templ.w + 1);
  assert(range.y + range.h <= src.h - templ.h + 1);

  const double side = std::sqrt(frac);
  const auto count_w = std::max<std::size_t>(
      1, static_cast<std::size_t>(std::ceil(range.w * side)));
  const auto count_h = std::max<std::size_t>(
      1, static_cast<std::size_t>(std::ceil(range.h * side)));
  const auto step_x = range.w / count_w;
  const auto step_y = range.h / count_h;

  // Number of grid points per row/column: the same points the sequential loop
  // visits (x = range.x, range.x + step_x, ... while x < range.x + range.w).
  const std::size_t nx = (range.w - 1) / step_x + 1;
  const std::size_t ny = (range.h - 1) / step_y + 1;

  auto eval = [&](std::size_t i) {
    const std::size_t x = range.x + (i % nx) * step_x;
    const std::size_t y = range.y + (i / nx) * step_y;

    std::uint64_t prune_at = bound;
    if (shared) prune_at = std::min(prune_at, shared->load(std::memory_order_relaxed));

    auto [cost, pxl_cnt] = sad_pruned(src, templ, x, y, prune_at);
    // Publish only exact costs: a candidate that wasn't pruned.
    if (shared && cost <= prune_at) write_min(*shared, cost);

    MatchResult r;
    r.x = x;
    r.y = y;
    r.cost = cost;
    r.pxl_cnt = pxl_cnt;
    return r;
  };

  // Combine: keep the better result, sum the work. The identity loses every
  // comparison (max cost, max position) and adds no work.
  MatchResult identity;
  identity.x = std::numeric_limits<std::size_t>::max();
  identity.y = std::numeric_limits<std::size_t>::max();
  identity.cost = std::numeric_limits<std::uint64_t>::max();
  identity.pxl_cnt = 0;

  auto monoid = parlay::binary_op(
      [](const MatchResult &a, const MatchResult &b) {
        MatchResult r = better_(a, b) ? a : b;
        r.pxl_cnt = a.pxl_cnt + b.pxl_cnt;
        return r;
      },
      identity);

  // delayed_tabulate: results are produced on the fly as the reduce consumes
  // them, so no array of nx*ny results is materialized.
  return parlay::reduce(parlay::delayed_tabulate(nx * ny, eval), monoid);
}

MatchResult with_rec_sampl(const Image &src, const Image &templ, Rect range,
                           std::uint64_t bound, std::uint64_t sample_bound) {

  const auto w = range.w;
  const auto h = range.h;
  const auto size = w * h;

  auto ms = rec_sampling(src, templ, range, bound, sample_bound);
  // auto ms = grid_points(src, templ, range, 0.01, bound);

  auto f = [&](std::size_t i) {
    const std::size_t x = range.x + i % w;
    const std::size_t y = range.y + i / w;
    auto [curr_sad, pxl_cnt] = sad_pruned(src, templ, x, y, ms.cost);
    return Candidate{curr_sad, i, pxl_cnt};
  };
  auto results = parlay::tabulate(size, f, 0);
  Candidate best = parlay::reduce(results, candidate_monoid);

  return MatchResult{range.x + best.idx % w, range.y + best.idx / w, best.cost,
                     best.pxl_cnt + ms.pxl_cnt};
}

MatchResult no_rec_sampl(const Image &src, const Image &templ, Rect range,
                         std::uint64_t bound) {

  const auto w = range.w;
  const auto h = range.h;
  const auto size = w * h;

  // auto ms = rec_sampling(src, templ, range, bound);
  auto ms = grid_points(src, templ, range, 0.01, bound);

  auto f = [&](std::size_t i) {
    const std::size_t x = range.x + i % w;
    const std::size_t y = range.y + i / w;
    auto [curr_sad, pxl_cnt] = sad_pruned(src, templ, x, y, ms.cost);
    return Candidate{curr_sad, i, pxl_cnt};
  };
  auto results = parlay::tabulate(size, f, 0);
  Candidate best = parlay::reduce(results, candidate_monoid);

  return MatchResult{range.x + best.idx % w, range.y + best.idx / w, best.cost,
                     best.pxl_cnt + ms.pxl_cnt};
}

MatchResult branch_and_bound(const Image &src, const Image &templ, Rect range,
                             std::uint64_t bound, std::uint64_t sample_bound,
                             std::atomic<std::uint64_t> &shared) {
  // Pick up anything other tiles have found so far.
  bound = std::min(bound, shared.load(std::memory_order_relaxed));

  // Base case: full search, pruning with (and publishing to) the shared bound.
  if (range.w * range.h <= sample_bound || range.w < 2 || range.h < 2) {
    return grid_points_par(src, templ, range, 1.0, bound, &shared);
  }

  // Sample this range; improvements are published as they're found.
  MatchResult best = grid_points_par(src, templ, range, 0.05, bound, &shared);
  const auto child_bound = std::min(bound, best.cost);

  auto quads = split_quadrants(range);
  auto results = parlay::tabulate(
      4,
      [&](std::size_t i) {
        return branch_and_bound(src, templ, quads[i], child_bound, sample_bound, shared);
      },
      1);

  std::uint64_t total_work = best.pxl_cnt;
  for (const auto &r : results) {
    total_work += r.pxl_cnt;
    if (better(r, best)) best = r;
  }
  best.pxl_cnt = total_work;
  return best;
}


MatchResult par_rec_sample(const Image &src, const Image &templ, uint64_t sample_bound) {
  return with_rec_sampl(src, templ,
                        {0, 0, src.w - templ.w + 1, src.h - templ.h + 1},
                        std::numeric_limits<std::uint64_t>::max(), sample_bound);
}

MatchResult par_no_rec_sample(const Image &src, const Image &templ) {
  return no_rec_sampl(src, templ,
                      {0, 0, src.w - templ.w + 1, src.h - templ.h + 1},
                      std::numeric_limits<std::uint64_t>::max());
}

MatchResult par_branch_and_bound(const Image &src, const Image &templ,
                                 std::uint64_t sample_bound) {
  // One shared bound per search, on its own cache line.
  alignas(64) std::atomic<std::uint64_t> shared{std::numeric_limits<std::uint64_t>::max()};
  return branch_and_bound(src, templ,
                          {0, 0, src.w - templ.w + 1, src.h - templ.h + 1},
                          std::numeric_limits<std::uint64_t>::max(), sample_bound,
                          shared);
}