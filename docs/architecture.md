# GPU Fabric Simulator — Architecture & Roadmap

## Tools

### Core Build

- **clang++** (Xcode CLT) — C++20
- **CMake 3.20+** + Ninja
- `brew install llvm` (optional, for clang-format / clang-tidy — keep the codebase disciplined from commit 1)

### Testing & Benchmarking

- **Catch2** (via CMake FetchContent) — unit tests for topology correctness, routing logic, event queue ordering
- **Google Benchmark** (later, for microbenchmarking hot paths like event loop, path lookup — not needed until Phase 4+)

### Data & Plotting (Python Side)

- **Python 3.11+** with `venv`
- **pandas**, **matplotlib** (or **plotly** for interactive heatmaps later), **numpy**
- C++ sim writes CSV/JSON; Python only reads — never couple them tighter than a file boundary

### Later (Cloud GPU Phase)

- **CUDA Toolkit** on cloud box (not local — Apple Silicon can't run CUDA)
- Reuse your Agnos-ML cloud setup/provider if available (avoid solving "how do I rent a GPU" twice)

### Project Hygiene

- Git from the start, tag each phase completion (`v0.1-phase1`, etc.) — serves as "here's the progression" for interviews
- `.clang-format` file checked in day 1

## Folder Structure

```
gpu-fabric-sim/
├── CMakeLists.txt
├── .clang-format
├── README.md
├── src/
│   ├── core/
│   │   ├── event.hpp / .cpp          # discrete-event primitives (Event, EventQueue)
│   │   ├── clock.hpp / .cpp          # virtual simulation clock
│   ├── topology/
│   │   ├── node.hpp
│   │   ├── link.hpp
│   │   ├── clos_generator.hpp / .cpp # fat-tree/Clos topology builder
│   ├── flow/
│   │   ├── flow.hpp / .cpp           # a flow between two nodes: size, start time, path
│   │   ├── allreduce_pattern.hpp / .cpp  # generates flow sets for ring/tree all-reduce
│   ├── routing/
│   │   ├── router.hpp                # abstract interface
│   │   ├── ecmp_router.cpp           # Phase 1 baseline
│   │   ├── congestion_router.cpp     # Phase 4 adaptive router
│   ├── sim/
│   │   ├── simulator.hpp / .cpp      # ties topology + flows + router + event queue together
│   │   ├── telemetry.hpp / .cpp      # per-link queue depth, drops, utilization tracking
│   ├── transport/                    # Phase 7, kept isolated — not on the sim's critical path
│   │   ├── udp_socket.hpp / .cpp
│   ├── rdma/                         # Phase 8, kept isolated, clearly labeled as modeled
│   │   ├── verbs_model.hpp / .cpp
│   └── main.cpp
├── tests/
│   ├── test_topology.cpp
│   ├── test_event_queue.cpp
│   ├── test_ecmp.cpp
│   └── test_congestion_router.cpp
├── bench/
│   └── run_comparison.cpp            # A/B harness: ECMP vs adaptive, writes results/*.csv
├── results/                          # CSV/JSON output, gitignored except a sample
├── viz/
│   ├── requirements.txt
│   ├── plot_fct.py                   # p50/p99 flow completion time plots
│   ├── plot_utilization.py
│   └── heatmap.py                    # Phase 6, live or replay heatmap
└── docs/
    └── architecture.md               # the plan we're writing now, checked in
```

### Key Design Call

**`transport/` and `rdma/` are siblings to the simulator core, not dependencies of it.** The discrete-event sim never links against real sockets. This architecturally enforces isolation — Phase 7/8 can never contaminate Phase 1-5 timing numbers.
## Step-wise Development Plan

### Phase 1 — Topology + Event Core + Static ECMP

- **Node, Link structs** — bandwidth, propagation delay, queue capacity
- **ClosGenerator** — build a k-ary fat-tree given k (radix), spitting out nodes + links with configurable BW/latency
- **EventQueue** (min-heap on event time) + **Clock**
- **Flow struct** — src, dst, size in bytes, arrival time
- **EcmpRouter** — hash-based path selection across available equal-cost paths
- **Simulator** — drives the event loop: flow arrival → path selection → per-hop transmission events → completion event
- **Unit tests** — topology has correct node/link counts; ECMP distributes flows across expected path count; event queue fires in time order

**Milestone:** Run N synthetic flows through a generated topology, print flow completion times to stdout. No congestion logic — just prove the plumbing works.

### Phase 2 — All-reduce Traffic Pattern

- **AllReducePattern** — generate the flow set for a ring or tree all-reduce over given GPU nodes and payload size
- Feed generated flows into the Phase 1 simulator

**Milestone:** CSV of flow completion times for one all-reduce run under ECMP.

### Phase 3 — Telemetry

- Add per-link state: queue depth over time, drop counter, utilization
- Simulator records telemetry snapshots at each event step

**Milestone:** CSV of per-link utilization/queue-depth time series.

### Phase 4 — Congestion-aware Router + A/B Harness

- **CongestionRouter** — on path selection, consult current link telemetry, avoid/reroute around hotspots (start simple — greedy least-loaded-path; iterate later)
- **bench/run_comparison.cpp** — run identical flow sets through both routers, multiple seeds, output p50/p99 FCT + utilization per router

**Milestone:** The actual number — "adaptive router reduced p99 FCT by X% over ECMP," with seed count and variance reported.

### Phase 5 — Python Plots

- **plot_fct.py, plot_utilization.py** — reading Phase 4 CSVs

**Milestone:** The plots that go in your writeup/portfolio README.

### Phase 6 — Live Heatmap (Cut First if Time-Constrained)

### Phase 7 — Toy UDP Transport Demo (Cut Second, Kept Isolated from Sim Timing)

### Phase 8 — Modeled RDMA Verbs Abstraction (Cut Third, or Reduced to Design Writeup)

### Phase 9 — Cloud GPU / CUDA (Optional)

Only if you decide the project needs a GPU-accelerated component to the simulator itself (e.g., simulating thousands of nodes fast enough to require parallelism). Worth deciding explicitly rather than defaulting into it: does Colossus care that the simulator uses CUDA, or that you can write CUDA (which Agnos-ML already proves)? If the latter, Phase 9 is optional for this project.