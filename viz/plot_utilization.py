"""
Plots per-seed mean link utilization and max queue depth, ECMP vs adaptive
congestion router, from results/phase4_comparison.csv.

Usage:
    python3 viz/plot_utilization.py [path/to/phase4_comparison.csv]

Output: viz/out/utilization_comparison.png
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

    fig, axes = plt.subplots(1, 2, figsize=(11, 5))

    ecmp = df[df.router == "ecmp"].sort_values("seed")
    adaptive = df[df.router == "adaptive"].sort_values("seed")

    ax = axes[0]
    ax.plot(ecmp.seed, ecmp.mean_link_utilization, "o-", label="ECMP", color="#d97b66")
    ax.plot(adaptive.seed, adaptive.mean_link_utilization, "o-", label="Adaptive", color="#4a7ba6")
    ax.set_xlabel("seed")
    ax.set_ylabel("mean link utilization")
    ax.set_title("Mean link utilization per seed")
    ax.legend()
    ax.grid(alpha=0.3)

    ax = axes[1]
    ax.plot(ecmp.seed, ecmp.max_queue_depth, "o-", label="ECMP", color="#d97b66")
    ax.plot(adaptive.seed, adaptive.max_queue_depth, "o-", label="Adaptive", color="#4a7ba6")
    ax.set_xlabel("seed")
    ax.set_ylabel("max queue depth (any link)")
    ax.set_title("Peak queue depth per seed")
    ax.legend()
    ax.grid(alpha=0.3)

    fig.suptitle("Fabric load: ECMP vs Adaptive Congestion Router")
    fig.tight_layout()

    out_path = out_dir / "utilization_comparison.png"
    fig.savefig(out_path, dpi=150)
    print(f"wrote {out_path}")


if __name__ == "__main__":
    main()