"""Summarize the checked benchmark CSV and regenerate its labelled figure."""
import argparse
import csv
from collections import defaultdict
from pathlib import Path
from statistics import median

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("raw", type=Path, help="benchmark_raw.csv or a replacement run")
parser.add_argument("output", type=Path, help="directory for summary and figure")
args = parser.parse_args()
groups = defaultdict(list)
with args.raw.open(newline="") as stream:
    for row in csv.DictReader(stream):
        groups[row["shape"], int(row["n"]), row["codec"]].append(row)

if len(groups) != 24:
    raise ValueError("expected 24 workload and codec groups")
counters = ("bytes", "value_or_null_tokens", "work_items", "peak_pending", "index_entries")
summary = []
for (shape, count, codec), rows in groups.items():
    if sorted(int(row["trial"]) for row in rows) != list(range(1, 10)):
        raise ValueError("expected trials 1 to 9")
    if any(row["status"] != "PASS" for row in rows):
        raise ValueError("benchmark contains an unchecked or failed trial")
    if any(len({row[key] for row in rows}) != 1 for key in counters):
        raise ValueError("counters vary across trials")
    samples = [float(row["decode_us"]) for row in rows]
    summary.append({
        "shape": shape, "n": count, "codec": codec, "trials": len(samples),
        "median_us": round(median(samples), 3), "min_us": min(samples), "max_us": max(samples),
        **{key: int(rows[0][key]) for key in counters}, "status": "PASS",
    })

args.output.mkdir(parents=True, exist_ok=True)
with (args.output / "benchmark_summary.csv").open("w", newline="") as stream:
    writer = csv.DictWriter(stream, fieldnames=summary[0])
    writer.writeheader()
    writer.writerows(summary)

try:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
except ImportError:
    raise SystemExit("Summary CSV saved. Install matplotlib to regenerate the figure.")

plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 10, "text.color": "#112735",
                     "axes.labelcolor": "#112735", "xtick.color": "#425866", "ytick.color": "#425866"})
fig, axes = plt.subplots(1, 3, figsize=(10, 3.55), sharey=True, layout="constrained")
for ax, (shape, title) in zip(axes, (("complete", "Complete"), ("left", "Left chain"), ("right", "Right chain"))):
    for codec, label, color, marker in (("markers", "Preorder + #", "#087970", "o"),
                                       ("pair", "Preorder + inorder", "#924818", "s")):
        rows = sorted((r for r in summary if r["shape"] == shape and r["codec"] == codec),
                      key=lambda r: r["n"])
        ys = [r["median_us"] for r in rows]
        limits = [[y - r["min_us"] for y, r in zip(ys, rows)],
                  [r["max_us"] - y for y, r in zip(ys, rows)]]
        ax.errorbar([r["n"] for r in rows], ys, yerr=limits, label=label, color=color,
                    marker=marker, linewidth=1.7, capsize=3)
    ax.set(xscale="log", yscale="log", title=title)
    ax.set_xticks([127, 1023, 8191, 65535], ["127", "1,023", "8,191", "65,535"])
    ax.tick_params(axis="x", labelsize=8)
    ax.grid(axis="y", color="#d8e1e5")
    ax.spines[["top", "right"]].set_visible(False)
axes[0].set_ylabel("Reconstruction time (µs)")
fig.supxlabel("Tree size (nodes, log scale)")
handles, labels = axes[0].get_legend_handles_labels()
fig.legend(handles, labels, loc="outside upper center", ncols=2, frameon=False)
fig.savefig(args.output / "reconstruction_time.png", dpi=210, facecolor="white")
