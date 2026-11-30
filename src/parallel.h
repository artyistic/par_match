#include "image.h"
#include "match.h"

MatchResult par_match(const Image &src, const Image &templ);
std::size_t par_num_workers();