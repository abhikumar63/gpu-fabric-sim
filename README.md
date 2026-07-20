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

Phase 1 complete: k-ary fat-tree topology generator, discrete-event core,
static ECMP router. `./build/fabric_sim` generates a k=4 topology, runs 200
synthetic flows through it, and prints p50/p95/p99/max flow completion time.

See `docs/architecture.md` for phase-by-phase status and design decisions —
in particular the Phase 1 link model simplification that needs revisiting
before Phase 4.
# gpu-fabric-sim
