# GPU Fabric Congestion Simulator & Router

A discrete-event simulator of a Clos/fat-tree GPU training fabric, built to
answer one measured question: **does a congestion-aware router actually beat
static ECMP on flow completion time for a real collective (all-reduce)
workload — and by how much?**

Answer: yes, on p99 flow completion time, consistently (30/30 seeds), by
~5%. Not on overall job completion time, where the effect is much smaller
(~0.5%) — and the full writeup explains why that gap is a real finding, not
a shortfall. See [`docs/architecture.md`](docs/architecture.md) for the
complete design log, every phase's verification, and the honest edges
(known simplifications, a build bug found via real testing, an assumption
that got corrected after actually running the code instead of trusting it).

![ECMP vs adaptive congestion router: p99 flow completion time](docs/images/fct_comparison.png)

![Live fabric heatmap: ECMP's static hotspots vs the adaptive router draining them](docs/images/heatmap.gif)

## What's in here

- **Topology**: configurable k-ary Clos/fat-tree generator
- **Discrete-event core**: per-hop dynamic routing (not a precomputed path —
  a congestion-aware router can genuinely reroute mid-flight)
- **Traffic**: dependency-driven ring all-reduce (a node can't send step N+1
  until it's received step N — this isn't just N independent flows)
- **Routing**: static ECMP baseline + an adaptive congestion-aware router,
  both real per-hop equal-cost-path implementations
- **Telemetry**: per-link queue depth, drops, utilization, streamed out in
  real time during the simulation
- **Benchmark harness**: multi-seed statistical A/B comparison with
  mean/stddev and per-seed win counts, not a single cherry-picked run
- **Visualization**: matplotlib plots + an animated side-by-side heatmap
- **Transport-layer demos**: real POSIX UDP sockets (Phase 7) and a
  mechanism-accurate modeled RDMA verbs abstraction (Phase 8) — both
  deliberately isolated from the simulator core, enforced at the CMake
  build-graph level, not just by convention

## Build (macOS / Linux)

Requires: CMake 3.20+, a C++20 compiler (Xcode CLT clang on macOS, g++/clang
on Linux). Ninja is optional.

```bash
cmake -B build -G Ninja      # or drop -G Ninja to use Makefiles
cmake --build build
```

## Run the tests

```bash
cmake --build build --target unit_tests unit_tests_isolated
ctest --test-dir build --output-on-failure
```

32 test cases, 348 assertions, all passing — core simulator logic
(`unit_tests`) and the isolated transport/RDMA modules (`unit_tests_isolated`)
build and run as two separate suites, matching the isolation the
architecture doc commits to.

## Run everything

```bash
./build/fabric_sim                     # single ring all-reduce, ECMP, telemetry -> results/
./build/run_comparison 8 30            # the headline benchmark: ECMP vs adaptive, 30 seeds
./build/heatmap_data 8 0               # dumps topology + telemetry for the heatmap
./build/udp_demo                       # real UDP sockets: throughput + ping-pong RTT
./build/rdma_demo                      # modeled RDMA WRITE vs modeled TCP, by message size
```

Then the Python layer:

```bash
python3 -m venv .venv && source .venv/bin/activate
pip install -r viz/requirements.txt
python3 viz/plot_fct.py            # -> viz/out/fct_comparison.png
python3 viz/plot_utilization.py    # -> viz/out/utilization_comparison.png
python3 viz/heatmap.py             # -> viz/out/heatmap.gif
```

## Result summary

k=4 fat-tree, 8 concurrent cross-pod all-reduce jobs, 30 seeds:

| Metric | ECMP | Adaptive | Reduction |
|---|---|---|---|
| Per-hop FCT p99 | 2.065 ± 0.220 ms | 1.957 ± 0.198 ms | 5.2% |
| Max job completion time | 47.96 ± 5.37 ms | 47.69 ± 5.32 ms | 0.55% |

Adaptive beat ECMP on p99 FCT in **30/30 seeds**. Full explanation of why
the job-completion number is so much smaller — and why that's a legitimate
result about *where* adaptive routing helps rather than a weak spot — is in
`docs/architecture.md`.

## Design notes worth knowing before reading the code

- **Phase 1 link model** is FIFO/exclusive-bandwidth, not max-min fair
  sharing across concurrent flows — a deliberate simplification, flagged,
  not hidden.
- **The adaptive router has perfect, zero-latency visibility** into link
  state — real telemetry has propagation delay this doesn't model. The
  ECMP-vs-adaptive comparison is still fair since both routers get the same
  instantaneous-information advantage.
- **A single ring all-reduce job produces zero congestion** on this fabric —
  by design, ring all-reduce is close to congestion-free. The benchmark
  scenario runs several concurrent, cross-pod-interleaved jobs specifically
  because that's what's needed to give the adaptive router something to fix.
  See `docs/architecture.md`'s Phase 3 section for the empirical finding
  that drove this.

Full phase-by-phase design log, every verification step, and two bugs found
and fixed via actually running the code (not just inspecting it) are in
[`docs/architecture.md`](docs/architecture.md).