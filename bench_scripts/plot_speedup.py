#!/usr/bin/env python3
"""Self-speedup plot from checker output.

Reads one file containing several checker runs (e.g. appended with >>), one
per worker count, and plots speedup = mean time at the fewest workers / mean
time at P workers, against the ideal (linear) speedup.

Worker counts are read from each run's header line ("impl=... workers=N ...").
If the file has no header lines (e.g. it was filtered with grep "min"), pass
the counts in order with --workers.

Usage:
    python3 plot_speedup.py self_speedup.txt
    python3 plot_speedup.py self_speedup.txt --workers 1 2 4 8 16 32 -o speedup.png
    python3 plot_speedup.py self_speedup.txt --stat max   # speedup of the slowest sample
"""

import argparse
import re
import sys
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.ticker import FixedLocator, FuncFormatter, NullLocator

HEADER_RE = re.compile(r"\bimpl=(\S+).*?\bworkers=(\d+)")
SUMMARY_RE = re.compile(
    r"min\s+([\d.]+)\s*ms\s*\|\s*max\s+([\d.]+)\s*ms\s*\|\s*mean\s+([\d.]+)\s*ms")

SERIES = "#257de0"   # categorical slot 1
TEXT = "#191919"
TEXT_2 = "#666666"
GRID = "#e6e6e6"
REF = "#9c9c9c"


def parse(path):
    """Returns (impl or None, [(workers or None, {"min","max","mean"}), ...])."""
    runs, impl, pending_workers = [], None, None
    for line in Path(path).read_text().splitlines():
        m = HEADER_RE.search(line)
        if m:
            impl = impl or m.group(1)
            pending_workers = int(m.group(2))
            continue
        m = SUMMARY_RE.search(line)
        if m:
            stats = {"min": float(m.group(1)), "max": float(m.group(2)),
                     "mean": float(m.group(3))}
            runs.append((pending_workers, stats))
            pending_workers = None
    return impl, runs


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("file")
    ap.add_argument("--workers", type=int, nargs="+",
                    help="worker counts, in the order the runs appear (if no headers)")
    ap.add_argument("--stat", choices=["mean", "min", "max"], default="mean",
                    help="which summary time to compute speedup from (default mean)")
    ap.add_argument("--title", help="plot title (default: from impl name)")
    ap.add_argument("--logx", action="store_true",
                    help="log-scale x axis (default linear, so ideal speedup is a straight line)")
    ap.add_argument("-o", "--out", default="self_speedup.png")
    args = ap.parse_args()

    impl, runs = parse(args.file)
    if not runs:
        sys.exit("no 'min ... | max ... | mean ...' lines found")

    if args.workers:
        if len(args.workers) != len(runs):
            sys.exit(f"--workers has {len(args.workers)} values but found {len(runs)} runs")
        workers = args.workers
    else:
        workers = [w for w, _ in runs]
        if any(w is None for w in workers):
            sys.exit("some runs have no 'workers=N' header; pass --workers 1 2 4 ...")

    pts = sorted(zip(workers, [s[args.stat] for _, s in runs]))
    base_w, base_t = pts[0]
    ws = [w for w, _ in pts]
    speedup = [base_t / t for _, t in pts]
    ideal = [w / base_w for w in ws]

    print(f"{'workers':>7} {args.stat + ' ms':>12} {'speedup':>8} {'efficiency':>10}")
    for (w, t), s, i in zip(pts, speedup, ideal):
        print(f"{w:>7} {t:>12.3f} {s:>8.2f} {s / i:>10.2f}")

    fig, ax = plt.subplots(figsize=(7.5, 5.2))
    fig.patch.set_facecolor("white")

    ax.plot(ws, ideal, color=REF, linewidth=1.5, linestyle="--", zorder=1)
    ax.annotate("ideal (linear)", (ws[-1], ideal[-1]), xytext=(-8, -4),
                textcoords="offset points", ha="right", va="top", color=TEXT_2, fontsize=9)

    ax.plot(ws, speedup, color=SERIES, linewidth=2, marker="o", markersize=7,
            markeredgecolor="white", markeredgewidth=1.5, zorder=3)
    for w, s in zip(ws, speedup):
        if w == base_w:
            continue  # the baseline is 1x by definition
        ax.annotate(f"{s:.1f}x", (w, s), xytext=(6, -14), textcoords="offset points",
                    ha="left", color=TEXT, fontsize=9)

    if args.logx:
        ax.set_xscale("log", base=2)
    ticks = sorted(set(ws))
    ax.xaxis.set_major_locator(FixedLocator(ticks))
    ax.xaxis.set_minor_locator(NullLocator())
    ax.xaxis.set_major_formatter(FuncFormatter(lambda v, _: f"{v:g}"))
    top = max(max(speedup), max(ideal))
    ax.yaxis.set_major_formatter(FuncFormatter(lambda v, _: f"{v:g}x"))
    ax.set_ylim(bottom=0, top=top * 1.08)
    ax.set_xlim(left=0 if not args.logx else None, right=max(ws) * (1.06 if not args.logx else 1.3))

    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    for side in ("left", "bottom"):
        ax.spines[side].set_color(TEXT_2)
        ax.spines[side].set_linewidth(0.8)
    ax.tick_params(colors=TEXT_2, labelsize=9)
    ax.grid(color=GRID, linewidth=0.8)
    ax.set_axisbelow(True)
    ax.set_xlabel("workers", color=TEXT_2, fontsize=10)
    ax.set_ylabel(f"self-speedup ({args.stat} time at {base_w} worker"
                  f"{'s' if base_w != 1 else ''} / {args.stat} time)",
                  color=TEXT_2, fontsize=10)

    title = args.title or (f"Self-speedup: {impl}" if impl else "Self-speedup")
    ax.set_title(title, loc="left", fontsize=12, color=TEXT, pad=10)

    fig.tight_layout()
    fig.savefig(args.out, dpi=180)
    print(f"wrote {args.out}")


if __name__ == "__main__":
    main()