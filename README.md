# Parallel Template Matching

Exact template matching (sum of absolute differences) with pruning, in a
sequential and several parallel (ParlayLib) versions.

## Test image

`artemis.jpg` is from NASA:
<https://images-assets.nasa.gov/image/KSC-20251016-PH-JBS01_0083/KSC-20251016-PH-JBS01_0083~large.jpg>

Convert it to grayscale:

```
ffmpeg -i imgs/raw/artemis.jpg -vf format=gray imgs/grey/artemis.jpg
```

## Third-party libraries

- **stb** (stb_image, stb_image_write) by Sean Barrett, for image loading and
  writing: [github.com/nothings/stb](https://github.com/nothings/stb).
  Public domain / MIT (dual-licensed), vendored in `external/`.
- **ParlayLib** (CMU), for parallel primitives and scheduling:
  [github.com/cmuparlay/parlaylib](https://github.com/cmuparlay/parlaylib).
  MIT license, fetched at build time by CMake.

## Build

```
make release
```

## Usage

```
./build-release/checker -impl NAME [-procs P] [-warmup W] [-n N] [-sample_bound B]

  -impl          matcher to run, one of:
                   par      parallel pruned, single-level sampling
                   par_bb   parallel branch and bound, recursive sampling (uses -sample_bound)
                   par_rec  parallel pruned, recursive sampling (uses -sample_bound)
                   seq_rec  sequential pruned, recursive sampling
  -procs         Parlay worker count, parallel impls only (default: all cores)
  -warmup        untimed matcher calls before measuring (default 1)
  -n             number of template samples, each timed once (default 5)
  -sample_bound  par_rec and par_bb: stop sampling when a tile has at most
                 this many positions (default 1000)
```

## Self-speedup results

Run the benchmark at each worker count:

```
for i in 1 4 8 16 32 64; do
  ./build-release/checker -impl par_bb -sample_bound 800 -n 100 -procs $i
done > results/self_speedup.txt
```

Keep only the summary lines:

```
grep "min" results/self_speedup.txt > results/summary.txt
```

Plot the self-speedup:

```
python3 plot_speedup.py results/summary.txt --workers 1 4 8 16 32 64 -o self_speedup.png
```