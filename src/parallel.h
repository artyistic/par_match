#include "image.h"
#include "match.h"

MatchResult par_rec_sample(const Image &src, const Image &templ, uint64_t sample_bound);
MatchResult par_no_rec_sample(const Image &src, const Image &templ);
MatchResult par_branch_and_bound(const Image &src, const Image &templ, uint64_t sample_bound);
std::size_t par_num_workers();