#include "image.h"
#include "match.h"

MatchResult match(const Image &src, const Image &templ);
MatchResult match_pruned(const Image &src, const Image &templ);
MatchResult match_pruned_rec(const Image &src, const Image &templ);