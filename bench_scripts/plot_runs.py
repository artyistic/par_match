#!/usr/bin/env python3
"""Plot per-sample distributions of two or three checker runs.

Usage:
    python3 plot_runs.py par=bench_results/par_pall.txt par_rec=bench_results/par_rec_pall.txt
    python3 plot_runs.py a=a.txt b=b.txt -o compare.png

The first run is the baseline for the paired-ratio panel. Needs matplotlib.
Panels:
  1. time per sample (box + individual samples, log scale)
  2. work per sample (% of exhaustive comparisons)
  3. paired time ratio, run / baseline, per sample (log scale; < 1 = faster)
  4. work vs time per sample (is time proportional to work?)
"""

import argparse
import math
import re
import sys
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

SAMPLE_RE = re.compile(
    r"^\s*sample\s+(\d+)\s+\((\d+)x(\d+)\):\s+([\d.]+)\s+ms\s+(\S+)")
PCT_RE = re.compile(r"^\s*percentage\s*=\s*([\d.]+)\s*%")

# Validated categorical slots (light mode), in fixed order; at most 3 series.
SERIES = ["#257de0", "#f47230", "#00b894"]
TEXT = "#191919"
TEXT_2 = "#666666"
GRID = "#e6e6e6"


def parse(path):
    samples, last = {}, None
    for line in Path(path).read_text().splitlines():
        m = SAMPLE_RE.match(line)
        if m:
            idx = int(m.group(1))
            samples[idx] = {"ms": float(m.group(4)), "pct": None}
            last = idx
            continue
        m = PCT_RE.match(line)
        if m and last is not None:
            samples[last]["pct"] = float(m.group(1))
    return samples


def plain_log_ticks(axis):
    """Plain numbers (0.5, 1, 2, 100) on a log axis instead of 10^x notation."""
    from matplotlib.ticker import FuncFormatter, LogLocator
    axis.set_major_locator(LogLocator(base=10, subs=(1.0, 2.0, 5.0)))
    axis.set_minor_formatter(FuncFormatter(lambda v, _: ""))
    axis.set_major_formatter(FuncFormatter(lambda v, _: f"{v:g}"))


def style(ax, title):
    ax.set_title(title, loc="left", fontsize=11, color=TEXT, pad=8)
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    for side in ("left", "bottom"):
        ax.spines[side].set_color(TEXT_2)
        ax.spines[side].set_linewidth(0.8)
    ax.tick_params(colors=TEXT_2, labelsize=9)
    ax.grid(axis="y", color=GRID, linewidth=0.8)
    ax.set_axisbelow(True)


def box_strip(ax, data, labels, ylabel, log):
    rng = np.random.default_rng(0)
    for k, (vals, lab) in enumerate(zip(data, labels)):
        bp = ax.boxplot([vals], positions=[k], widths=0.45, patch_artist=True,
                        showfliers=False, medianprops={"color": TEXT, "linewidth": 2},
                        whiskerprops={"color": TEXT_2}, capprops={"color": TEXT_2},
                        boxprops={"edgecolor": SERIES[k], "linewidth": 1.5})
        bp["boxes"][0].set_facecolor(SERIES[k] + "22")
        jitter = rng.uniform(-0.16, 0.16, len(vals))
        ax.scatter(k + jitter, vals, s=16, color=SERIES[k], alpha=0.75,
                   edgecolors="white", linewidths=0.6, zorder=3)
        med = float(np.median(vals))
        ax.annotate(f"median {med:.3g}", (k + 0.27, med), color=TEXT, fontsize=8.5,
                    va="center")
    ax.set_xticks(range(len(labels)), labels, color=TEXT, fontsize=10)
    ax.set_xlim(-0.6, len(labels) - 0.2)
    ax.set_ylabel(ylabel, color=TEXT_2, fontsize=9)
    if log:
        ax.set_yscale("log")
        plain_log_ticks(ax.yaxis)


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("runs", nargs="+", help="label=path (2 or 3 runs)")
    ap.add_argument("-o", "--out", default="compare.png")
    args = ap.parse_args()
    if not 2 <= len(args.runs) <= 3:
        sys.exit("give 2 or 3 runs")

    labels, runs = [], []
    for spec in args.runs:
        lab, _, path = spec.partition("=") if "=" in spec else (Path(spec).stem, "", spec)
        labels.append(lab)
        runs.append(parse(path))

    common = sorted(set.intersection(*(set(r) for r in runs)))
    if not common:
        sys.exit("no samples in common")
    times = [np.array([r[i]["ms"] for i in common]) for r in runs]
    pct_ok = all(r[i]["pct"] is not None for r in runs for i in common)
    pcts = [np.array([r[i]["pct"] for i in common]) for r in runs] if pct_ok else None

    fig, axes = plt.subplots(2, 2, figsize=(11, 8.2))
    fig.patch.set_facecolor("white")
    (a1, a2), (a3, a4) = axes

    # 1. time distribution
    style(a1, "Time per sample")
    box_strip(a1, times, labels, "ms (log scale)", log=True)

    # 2. work distribution
    style(a2, "Work per sample")
    if pcts is not None:
        box_strip(a2, pcts, labels, "% of exhaustive comparisons", log=False)
    else:
        a2.text(0.5, 0.5, "percentage missing for some samples", ha="center",
                transform=a2.transAxes, color=TEXT_2)

    # 3. paired ratio histogram(s)
    style(a3, f"Paired time ratio vs {labels[0]}  (< 1 = faster)")
    all_ratios = [times[k] / times[0] for k in range(1, len(runs))]
    lo = min(r.min() for r in all_ratios)
    hi = max(r.max() for r in all_ratios)
    lo, hi = min(lo, 0.9), max(hi, 1.1)
    bins = np.logspace(math.log10(lo), math.log10(hi), 30)
    for k, ratios in enumerate(all_ratios, start=1):
        a3.hist(ratios, bins=bins, color=SERIES[k], alpha=0.85 if len(all_ratios) == 1 else 0.6,
                edgecolor="white", linewidth=1, label=labels[k])
        gm = float(np.exp(np.mean(np.log(ratios))))
        faster = int((ratios < 1).sum())
        a3.axvline(gm, color=SERIES[k], linewidth=2, linestyle="--")
        a3.annotate(f"{labels[k]}: geomean {gm:.2f}, faster on {faster}/{len(ratios)}",
                    (0.02, 0.95 - 0.08 * (k - 1)), xycoords="axes fraction",
                    color=TEXT, fontsize=8.5, va="top")
    a3.axvline(1.0, color=TEXT_2, linewidth=1)
    a3.set_xscale("log")
    plain_log_ticks(a3.xaxis)
    a3.set_xlabel(f"time(run) / time({labels[0]})", color=TEXT_2, fontsize=9)
    a3.set_ylabel("samples", color=TEXT_2, fontsize=9)

    # 4. work vs time
    style(a4, "Work vs time per sample")
    if pcts is not None:
        for k, lab in enumerate(labels):
            a4.scatter(pcts[k], times[k], s=18, color=SERIES[k], alpha=0.75,
                       edgecolors="white", linewidths=0.6, label=lab)
        a4.set_xscale("log")
        a4.set_yscale("log")
        plain_log_ticks(a4.xaxis)
        plain_log_ticks(a4.yaxis)
        a4.set_xlabel("% of exhaustive comparisons (log)", color=TEXT_2, fontsize=9)
        a4.set_ylabel("ms (log)", color=TEXT_2, fontsize=9)
        a4.grid(axis="x", color=GRID, linewidth=0.8)
        a4.legend(frameon=False, fontsize=9, labelcolor=TEXT)

    fig.suptitle(f"{' vs '.join(labels)}  -  {len(common)} samples",
                 x=0.06, ha="left", fontsize=13, color=TEXT)
    fig.tight_layout(rect=(0, 0, 1, 0.96))
    fig.savefig(args.out, dpi=180)
    print(f"wrote {args.out}")


if __name__ == "__main__":
    main()