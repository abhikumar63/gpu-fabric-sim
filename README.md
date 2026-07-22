# GPU Fabric Congestion Simulator & Router

Discrete-event simulator of a Clos/fat-tree GPU training fabric. Measures
whether a congestion-aware router beats static ECMP on flow completion time
for an all-reduce workload. See `docs/architecture.md` for the full design
and phase plan.

## Build (macOS / Linux)

Requires: CMake 3.20+, a C++20 compiler (Xcode CLT clang on macOS, g++/clang
on Linux), Ninja (optional, faster builds).

```bash
cmake -B build -G Ninja
cmake --build build
./build/fabric_sim
```

Run tests:

```bash
cmake --build build --target unit_tests
ctest --test-dir build
```

## Status

Phase 5 complete: fat-tree topology, discrete-event core, per-hop dynamic
routing (ECMP baseline + adaptive congestion-aware router), dependency-driven
all-reduce traffic pattern, live telemetry, an A/B benchmark harness, and
Python plots of the results.

- `./build/fabric_sim` — single ring all-reduce over 16 hosts, ECMP routed,
  writes flow-level and telemetry CSVs to `results/`.
- `./build/run_comparison [num_jobs] [num_seeds]` — the headline benchmark:
  ECMP vs adaptive router across N randomized seeds of concurrent, cross-pod
  all-reduce jobs. Default: 8 jobs, 30 seeds. Writes
  `results/phase4_comparison.csv` and prints a summary with mean/stddev and
  per-seed win count.
- `pip install -r viz/requirements.txt && python3 viz/plot_fct.py && python3 viz/plot_utilization.py`
  — reads `results/phase4_comparison.csv`, writes `viz/out/fct_comparison.png`
  and `viz/out/utilization_comparison.png`.

**Result summary** (k=4, 8 concurrent jobs, 30 seeds): adaptive routing beat
ECMP on p99 flow completion time in 30/30 seeds (5.2% mean reduction), with
a much smaller effect on overall job completion time (0.55%) — see
`docs/architecture.md` for the full results table and why those two numbers
diverge; it's a real finding, not a bug.

See `docs/architecture.md` for phase-by-phase status and design decisions —
in particular the Phase 1 link model simplification (FIFO exclusive
bandwidth, not max-min fair sharing) that still applies to every phase, and
the adaptive router's "perfect telemetry visibility" simplification.