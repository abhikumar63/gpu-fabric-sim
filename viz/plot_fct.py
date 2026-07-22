"""
Plots the Phase 4 A/B benchmark results: ECMP vs adaptive congestion router,
p50/p99 flow completion time and job completion time, across all seeds in
results/phase4_comparison.csv.

Usage:
    python3 viz/plot_fct.py [path/to/phase4_comparison.csv]

Output: viz/out/fct_comparison.png
"""
import sys
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import pandas as pd


def main():
    csv_path = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("results/phase4_comparison.csv")
    if not csv_path.exists():
        print(f"error: {csv_path} not found. Run ./build/run_comparison first.")
        sys.exit(1)

    df = pd.read_csv(csv_path)
    out_dir = Path("viz/out")
    out_dir.mkdir(parents=True, exist_ok=True)

    fig, axes = plt.subplots(1, 3, figsize=(15, 5))

    metrics = [
        ("p50_fct_ms", "Per-hop FCT p50 (ms)"),
        ("p99_fct_ms", "Per-hop FCT p99 (ms)"),
        ("max_job_completion_ms", "Job completion time (ms)"),
    ]

    for ax, (col, title) in zip(axes, metrics):
        ecmp_vals = df[df.router == "ecmp"][col]
        adaptive_vals = df[df.router == "adaptive"][col]
        ax.boxplot(
            [ecmp_vals, adaptive_vals],
            labels=["ECMP", "Adaptive"],  # deprecated name in mpl>=3.9 but still works; kept for compatibility with older mpl on your machine
            patch_artist=True,
            boxprops=dict(facecolor="#a8c6e8"),
            medianprops=dict(color="#1a1a1a"),
        )
        ax.set_title(title)
        ax.set_ylabel("ms")
        ax.grid(axis="y", alpha=0.3)

        reduction = 100 * (1 - adaptive_vals.mean() / ecmp_vals.mean())
        ax.text(
            0.5, 0.02, f"mean reduction: {reduction:.1f}%",
            transform=ax.transAxes, ha="center", fontsize=9, color="#444",
        )

    n_seeds = df.seed.nunique()
    fig.suptitle(f"ECMP vs Adaptive Congestion Router — {n_seeds} seeds")
    fig.tight_layout()

    out_path = out_dir / "fct_comparison.png"
    fig.savefig(out_path, dpi=150)
    print(f"wrote {out_path}")


if __name__ == "__main__":
    main()