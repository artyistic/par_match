#!/usr/bin/env python3
"""Run the checker for `par` and `par_rec` and compare their performance.

Usage (from the project root):
    python3 bench_par.py                         # 100 samples, all cores
    python3 bench_par.py --procs 1 2 4 8         # sweep worker counts
    python3 bench_par.py --procs 1 8 --seq       # also run seq_rec as the sequential baseline
    python3 bench_par.py --checker ./build-release/checker --n 100 --warmup 1

Raw checker outputs are saved in --out (default bench_results/), one file per run,
so they can be re-analysed later (e.g. with compare_runs.py).
"""

import argparse
import re
import statistics
import subprocess
import sys
from pathlib import Path

SAMPLE_RE = re.compile(
    r"^\s*sample\s+(\d+)\s+\((\d+)x(\d+)\):\s+([\d.]+)\s+ms\s+(\S+)")
PCT_RE = re.compile(r"^\s*percentage\s*=\s*([\d.]+)\s*%")
WORKERS_RE = re.compile(r"workers=(\d+)")


def parse(text):
    """Returns ({index: {"ms", "pct", "status", "size"}}, workers or None)."""
    samples, last, workers = {}, None, None
    for line in text.splitlines():
        if workers is None:
            m = WORKERS_RE.search(line)
            if m:
                workers = int(m.group(1))
        m = SAMPLE_RE.match(line)
        if m:
            idx = int(m.group(1))
            samples[idx] = {"size": f"{m.group(2)}x{m.group(3)}",
                            "ms": float(m.group(4)),
                            "status": m.group(5), "pct": None}
            last = idx
            continue
        m = PCT_RE.match(line)
        if m and last is not None:
            samples[last]["pct"] = float(m.group(1))
    return samples, workers


def run(checker, impl, procs, n, warmup, out_dir):
    """Runs one checker configuration, saves its output, returns parsed results."""
    cmd = [checker, "-impl", impl, "-n", str(n), "-warmup", str(warmup)]
    if procs:
        cmd += ["-procs", str(procs)]
    tag = f"{impl}_p{procs if procs else 'all'}"
    print(f"running {' '.join(cmd)} ...", flush=True)
    proc = subprocess.run(cmd, capture_output=True, text=True)
    (out_dir / f"{tag}.txt").write_text(proc.stdout)
    if proc.stderr.strip():
        (out_dir / f"{tag}.stderr.txt").write_text(proc.stderr)
    samples, workers = parse(proc.stdout)
    if not samples:
        sys.exit(f"no results from {tag}; stderr:\n{proc.stderr}")
    fails = sum(1 for s in samples.values() if s["status"] != "ok")
    if proc.returncode != 0 or fails:
        print(f"  WARNING: {tag} exit code {proc.returncode}, {fails} failed samples",
              file=sys.stderr)
    return {"tag": tag, "impl": impl, "procs": procs, "workers": workers,
            "samples": samples, "fails": fails}


def stats(run_):
    times = [s["ms"] for s in run_["samples"].values()]
    pcts = [s["pct"] for s in run_["samples"].values() if s["pct"] is not None]
    return {
        "mean_ms": statistics.mean(times),
        "median_ms": statistics.median(times),
        "total_ms": sum(times),
        "mean_pct": statistics.mean(pcts) if pcts else float("nan"),
        "median_pct": statistics.median(pcts) if pcts else float("nan"),
    }


def head_to_head(a, b):
    """Per-sample comparison of run b against run a (ratio < 1 means b is faster)."""
    common = sorted(set(a["samples"]) & set(b["samples"]))
    ratios = [b["samples"][i]["ms"] / a["samples"][i]["ms"]
              for i in common if a["samples"][i]["ms"] > 0]
    return {
        "n": len(ratios),
        "median_ratio": statistics.median(ratios),
        "geomean_ratio": statistics.geometric_mean(ratios),
        "b_faster": sum(1 for r in ratios if r < 1),
    }


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--checker", default="./build-release/checker")
    ap.add_argument("--n", type=int, default=100, help="samples per run (default 100)")
    ap.add_argument("--warmup", type=int, default=1)
    ap.add_argument("--procs", type=int, nargs="+", default=[0],
                    help="worker counts to test; 0 = all cores (default)")
    ap.add_argument("--seq", action="store_true",
                    help="also run seq_rec once as the sequential baseline")
    ap.add_argument("--out", default="bench_results", help="directory for raw outputs")
    args = ap.parse_args()

    if not Path(args.checker).exists():
        sys.exit(f"checker not found: {args.checker} (build with `make release`?)")
    out_dir = Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)

    seq = run(args.checker, "seq_rec", 0, args.n, args.warmup, out_dir) if args.seq else None
    results = {}  # (impl, procs) -> run
    for p in args.procs:
        for impl in ("par", "par_rec"):
            results[(impl, p)] = run(args.checker, impl, p, args.n, args.warmup, out_dir)

    # ---- per-configuration table ----
    print()
    header = (f"{'impl':<8} {'workers':>7} {'mean ms':>10} {'median ms':>10} "
              f"{'total s':>9} {'mean work%':>10} {'fails':>5}")
    if seq:
        header += f" {'speedup vs seq':>15}"
    print(header)
    print("-" * len(header))
    seq_total = stats(seq)["total_ms"] if seq else None
    rows = ([seq] if seq else []) + [results[k] for k in sorted(results, key=lambda k: (k[1], k[0]))]
    for r in rows:
        s = stats(r)
        workers = r["workers"] if r["workers"] is not None else 1
        line = (f"{r['impl']:<8} {workers:>7} {s['mean_ms']:>10.2f} {s['median_ms']:>10.2f} "
                f"{s['total_ms'] / 1000:>9.2f} {s['mean_pct']:>10.2f} {r['fails']:>5}")
        if seq:
            line += f" {seq_total / s['total_ms']:>15.2f}"
        print(line)

    # ---- par_rec vs par, per worker count ----
    print("\npar_rec vs par (per-sample time ratio; < 1 means par_rec is faster):")
    for p in args.procs:
        a, b = results[("par", p)], results[("par_rec", p)]
        h = head_to_head(a, b)
        sa, sb = stats(a), stats(b)
        workers = b["workers"] if b["workers"] is not None else "?"
        print(f"  workers={workers}: median ratio {h['median_ratio']:.3f}, "
              f"geomean {h['geomean_ratio']:.3f}, par_rec faster on {h['b_faster']}/{h['n']}; "
              f"mean work {sa['mean_pct']:.2f}% (par) vs {sb['mean_pct']:.2f}% (par_rec)")

    # ---- self-speedup, if more than one worker count ----
    if len(args.procs) > 1:
        print("\nself-speedup (total time at fewest workers / total time):")
        base_p = min(args.procs, key=lambda p: (p == 0, p))  # smallest explicit count
        for impl in ("par", "par_rec"):
            base = stats(results[(impl, base_p)])["total_ms"]
            parts = []
            for p in args.procs:
                r = results[(impl, p)]
                w = r["workers"] if r["workers"] is not None else p
                parts.append(f"{w}w: {base / stats(r)['total_ms']:.2f}x")
            print(f"  {impl:<8} " + "  ".join(parts))

    print(f"\nraw outputs in {out_dir}/")


if __name__ == "__main__":
    main()