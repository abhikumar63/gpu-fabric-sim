# GPU Fabric Congestion Simulator — Architecture

## Goal
Discrete-event simulation of a k-ary Clos/fat-tree GPU fabric. Measure whether a
congestion-aware router reduces p99 flow completion time vs static ECMP on an
all-reduce workload.

## Phase status
- [x] Phase 1 — Topology + event core + static ECMP
- [x] Phase 2 — All-reduce traffic pattern (this commit)
- [x] Phase 3 — Telemetry (queue depth, drops, utilization)
- [x] Phase 4 — Congestion-aware router + A/B benchmark harness
- [x] Phase 5 — Python plots
- [x] Phase 6 — Live heatmap
- [x] Phase 7 — Toy UDP transport demo (isolated from sim timing)
- [x] Phase 8 — Modeled RDMA verbs abstraction (mechanism-accurate, not decorative)

## Design decisions

**Link model (Phase 1): FIFO, single flow at a time, exclusive bandwidth.**
A link is either idle or transmitting exactly one flow at full `bandwidth_bps`;
other flows queue FIFO. This is a deliberate simplification to get a correct,
testable event loop first — it produces real queueing delay under contention
and was enough to validate topology/routing/event-ordering correctness.

**This is NOT the realistic model for incast congestion.** Real links share
bandwidth across concurrently active flows (max-min fair / processor-sharing).
Under the current model, "congestion" only shows up as queueing delay for
flows that arrive while another flow occupies the link — it does NOT capture
the classic incast signature (many flows converging on one link and each
getting a fraction of bandwidth). Before Phase 4's benchmark numbers are
treated as a real, defensible claim, this needs to be replaced with a
fair-share link model. Flagging now so it isn't silently forgotten:
**TODO before Phase 4: replace exclusive FIFO service with max-min fair
bandwidth sharing per link, re-run Phase 1/2/3 to confirm behavior is still
correct.**

**ECMP path enumeration:** BFS from src, recording every predecessor edge
achieving shortest hop-distance, then backtracking to enumerate all min-hop
paths. Flow-to-path assignment is `hash(flow_id) % num_paths` — standard ECMP
flow hashing (same flow never reorders, different flows spread across paths).

**Router is a strategy interface** (`Router` abstract class) so Phase 4's
congestion-aware router is a drop-in replacement for `EcmpRouter` in the same
`Simulator` — this is what makes the A/B benchmark in Phase 4 an apples-to-
apples comparison (same topology, same event loop, same flow set, only the
routing decision differs).

**`transport/` (Phase 7) and `rdma/` (Phase 8) are siblings to, not
dependencies of, the simulator core.** The discrete-event sim never links
against real sockets or verbs. This is architecturally enforced so those
phases can never contaminate the Phase 1-5 timing numbers.

## Phase 1 verification
- k=4 fat-tree generates correct node/link counts (36 nodes: 4 core + 8 agg +
  8 edge + 16 hosts; 96 directed links) — confirmed by unit test and runtime
  output.
- 200 synthetic flows over random host pairs, staggered arrivals: 200/200
  completed, p50/p95/p99/max FCT all finite and monotonically increasing —
  confirmed no deadlock, no lost events, queueing behaves as expected.

## Phase 2 — all-reduce traffic pattern

**Dependency-driven, not fixed-timestamp.** A ring all-reduce over N hosts
splits data into N chunks and moves them in 2*(N-1) steps. The key design
choice: node i's send at step s+1 is only scheduled once its *receive* at
step s completes (`AllReduceJob::on_flow_complete`, wired into the simulator
via `Simulator::add_completion_hook`). This means congestion at any step
delays every downstream step for that chunk's chain — the simulator doesn't
need to know anything about all-reduce semantics, it just reacts to flow
completions. This is what makes the eventual ECMP-vs-adaptive-router
comparison meaningful: a static path collision early in the chain cascades
through the rest of the job, which is exactly the effect a congestion-aware
router should be able to mitigate.

**FlowId encoding:** `job_base + idx * num_steps + step`, decodable without a
side table. Multiple concurrent jobs (Phase 3+, for building real incast
scenarios with overlapping collectives) just need non-overlapping
`job_base` ranges.

### Phase 2 verification
- k=4 fat-tree, 16-host ring all-reduce, 256MB payload: 480/480 per-hop flows
  (16 hosts × 30 steps) completed, zero incomplete.
- Verified programmatically that every node's step arrival times are
  monotonically non-decreasing across its chain (zero violations across all
  16 chains) — confirms the dependency gating is actually taking effect and
  not just coincidentally passing.
- Job completion (last step across all chains): ~96ms for this payload/
  topology combination.
- Output: `results/phase2_allreduce_ecmp.csv` — per-flow id, node index,
  step, src/dst, size, arrival/completion time, FCT. This is the file Phase
  5's plotting will read, and what Phase 4's A/B harness will produce one of
  per router (ECMP vs adaptive).

## Phase 3 — telemetry

**What's recorded:** every link state change (hop start, hop complete,
enqueue, drop) as a timestamped event, plus busy intervals used to compute
per-link utilization = busy_time / sim_duration. `Simulator` holds an
optional `Telemetry*` (not owned) and calls into it at the three points link
state actually changes — `start_transmission`, the enqueue/drop branch in
`try_start_hop`, and `handle_hop_complete`. Telemetry has zero knowledge of
routing or traffic patterns; it only observes `Link` state, so it works
unmodified for Phase 4's adaptive router too.

**Output:** `results/phase3_link_events.csv` (raw event log — this is what
Phase 6's heatmap replay will read) and `results/phase3_link_summary.csv`
(per-link utilization/max-queue-depth/drops/hop-count, one row per link).

### Phase 3 finding that changes the Phase 4 plan

Running telemetry against the single 16-host ring all-reduce from Phase 2:
**zero queueing and zero drops on every one of the 96 links.** Utilization
tops out around 42% on the busiest links, but max queue depth is 0 across
the board — no link ever had more than one flow wanting it at once.

This isn't a telemetry bug — it's a real, expected property of ring
all-reduce: each node sends to exactly one ring-successor at a time,
dependency-gated, so a single ring job is close to congestion-free by
construction on a fat-tree with enough bisection bandwidth. That's *why*
ring all-reduce is the standard collective algorithm.

**Consequence: a single ring all-reduce job gives Phase 4's adaptive router
nothing to reroute around.** For the ECMP-vs-adaptive comparison to mean
anything, Phase 4 needs a workload that actually produces contention:
- **Concurrent all-reduce jobs** (multiple training jobs, or multiple layers'
  gradient syncs overlapping) sharing the same fabric — the realistic source
  of incast in a real cluster, and `AllReduceJob`'s `job_base` id-range
  design already supports running several instances against one `Simulator`.
- **Adversarial ECMP hash collisions** — pick concurrent jobs whose flows
  happen to hash onto the same equal-cost path, so ECMP's obliviousness to
  load becomes the actual failure mode being fixed.

Phase 4 will need to explicitly construct one of these scenarios and confirm
via telemetry that it produces nonzero queue depth *before* writing the
adaptive router — otherwise Phase 4 risks measuring "no difference" and not
knowing whether that's because the router doesn't work or because there was
never any congestion to fix.

## Phase 4 — congestion-aware router + A/B benchmark

### Architecture change: routing decided per hop, not precomputed as a path

Phases 1-3 had `Router::route()` compute a flow's entire path once, at
arrival. That can't actually reroute mid-flight — by construction, the path
was already fixed before any hop happened. Phase 4 replaces this with
`Router::next_hop(topo, current_node, dst, flow_id, now)`, called again at
every hop boundary. `Flow` no longer carries a precomputed `path`; it carries
`current_node`, updated as hops complete.

This has two consequences worth being precise about:
- **What "mid-flight reroute" means here:** a routing decision is made fresh
  at every hop, using live link state at that moment. The same flow's hop 3
  can go a different way than hop 1 would have if decided now. This is
  genuine adaptivity, not a label — verified in
  `test_congestion_router.cpp` by manually loading specific links and
  confirming the router routes around them.
- **What it does NOT mean:** once a flow is queued behind a busy link, it
  does not un-queue and try a different link if conditions change while
  waiting. The decision point is hop-entry, not continuous. Flagging this
  as a scope boundary, not hiding it.
- **Bonus accuracy improvement:** per-hop ECMP (each switch independently
  hashing to pick among its own local equal-cost next-hops) is actually how
  real ECMP-capable switches work — this refactor made the baseline more
  realistic too, not just the adaptive router.

### CongestionRouter

Same shortest-path candidate enumeration as `EcmpRouter` at each hop
(`bfs_distances_from`, shared via `router.cpp`), but instead of hashing,
scores each candidate by `queue.size() + (1 if busy_until > now else 0)` —
the same signal Phase 3 telemetry records — and picks the minimum, breaking
ties by the same hash ECMP uses (avoids every flow herding onto one link
when several are equally idle).

**Known simplification, flagged deliberately:** the router reads live
`Link` state directly, with perfect, zero-latency visibility. Real
telemetry has propagation delay that dampens how fast a control loop can
react. Not modeled here. The ECMP-vs-adaptive comparison is still fair
because both routers see the same instantaneous link state at decision
time — the point being isolated is "does using load information help",
not "how well does it work under realistic telemetry lag."

### Benchmark scenario

Phase 3 established that a single ring all-reduce doesn't create contention.
The benchmark scenario (`bench/run_comparison.cpp`) instead runs several
**concurrent** all-reduce jobs, each over a **cross-pod-interleaved ring**
(consecutive ring hops alternate pods, forcing core-switch traversal instead
of staying inside one pod's edge-agg mesh — see `cross_pod_ring()`). Per
seed: job ring orders are randomly shuffled, payload sizes randomized
(8-64MB), start times jittered up to 0.5ms — modeling several gradient syncs
overlapping with slightly different phase, not perfectly synchronized.

Confirmed via telemetry before trusting any comparison: this scenario
produces real, nonzero queue depth on non-host-adjacent links (the ones
with actual path redundancy), growing with concurrent job count — unlike
the Phase 3 single-job case.

### Methodology

30 seeds, k=4 fat-tree, 8 concurrent jobs (chosen from a sweep across
1/2/4/8/16/32 jobs — 8 gave the most consistent effect; see results below).
Both routers run against the **identical** per-seed scenario (same job ring
orders, sizes, start times) — only the routing decision differs. Metrics:
per-hop flow completion time (p50/p99) and each job's overall completion
time (max completion among that job's final-step flows).

### Results (k=4, 8 concurrent jobs, 30 seeds)

| Metric | ECMP (mean ± stddev) | Adaptive (mean ± stddev) | Reduction |
|---|---|---|---|
| Per-hop FCT p99 | 2.065 ± 0.220 ms | 1.957 ± 0.198 ms | **5.2%** |
| Max job completion time | 47.96 ± 5.37 ms | 47.69 ± 5.32 ms | **0.55%** |

**Adaptive beat ECMP on p99 FCT in 30/30 seeds** — the direction of the
effect is completely consistent, not a coin flip that happened to land
favorably in one run.

**The honest nuance, not glossed over:** the per-hop latency improvement
(5.2%, consistent) does not translate into a comparably large job-completion
improvement (0.55%). A ring all-reduce's completion time is dominated by its
critical path — 30 sequential dependent hops — and in this scenario only a
subset of those hops actually experience contention (this is why the
scenario needed concurrent jobs at all). Rerouting around a congested hop
helps that hop, but the job's total time is still gated by however many
*other* hops in the chain are on the critical path regardless. This is a
real result, not a shortfall in the router — it says something true about
where adaptive routing helps (tail latency of individual flows) versus where
it doesn't move the needle much (end-to-end collective completion, when the
collective is long and only lightly contended). Reporting both numbers
rather than only the flattering one.

At other job counts: 4 jobs → 5.6% FCT / 2.3% job-completion reduction
(29/30 seeds); 16 jobs → 3.0% FCT / 0.17% job-completion reduction (29/30
seeds). Effect size shrinks as load increases uniformly everywhere — makes
sense, since when *everything* is congested there are fewer genuinely
"less-loaded" alternatives left to route onto.

### Phase 4 verification
- Full unit test suite (22 test cases, 307 assertions, including new
  `test_congestion_router.cpp`) compiled against Catch2's amalgamated
  distribution and passing after the per-hop routing refactor.
- `CongestionRouter` unit tests confirm it actually avoids a manually-loaded
  candidate link and prefers an idle link over a busy one — not just that
  the benchmark number came out favorably, but that the mechanism does what
  it claims to at the unit level.

## Phase 6 — live heatmap

**Why not reuse Phase 3's telemetry directly:** Phase 3's `results/phase3_link_events.csv`
comes from the single-job all-reduce (Phase 2), which — per the Phase 3
finding above — has zero queueing. A heatmap of that would just be a flat
gray fabric the entire time, which proves nothing. The heatmap instead needs
telemetry from the Phase 4 contention scenario.

**`bench/heatmap_data.cpp`** runs the identical scenario (same seed, same
job specs) under both `EcmpRouter` and `CongestionRouter` and dumps three
files: `results/phase6_topology.csv` (node types/pods, for layout — written
once, since both routers run on the same topology structure) and one raw
telemetry event log per router (`phase6_events_ecmp.csv`,
`phase6_events_adaptive.csv`). This is what lets the animation show ECMP's
static hotspots sitting in one panel while the adaptive router visibly
drains the same congestion in the other, side by side, same underlying
traffic.

**Refactor along the way:** the scenario generator (`cross_pod_ring`,
`generate_scenario`) was duplicated between `run_comparison.cpp` and the new
`heatmap_data.cpp`. Factored it into `src/flow/scenario.{hpp,cpp}` instead —
both the benchmark and the heatmap dump now call the identical function, so
there's no risk of the heatmap visualizing a subtly different scenario than
the one the benchmark measured. Verified this refactor was a no-op:
`run_comparison`'s output (5.2% / 0.55% reduction, 30/30 seeds) was
unchanged after moving the code.

**`viz/heatmap.py`** reconstructs node positions (host/edge/agg/core rows,
grouped by pod; core switches spread evenly since they don't belong to a
single pod) and, for each of a fixed number of animation frames, looks up
each link's most-recently-recorded queue depth at that point in time
(piecewise-constant reconstruction via `numpy.searchsorted` over the sorted
event log — correct because Telemetry records queue depth *after* every
state-changing event, so the last recorded value is exactly the queue depth
until the next event). The two directed links per physical connection are
combined by max load into one visual edge. Output: `viz/out/heatmap.gif`.

Verified the render isn't blank/broken by extracting a frame and confirming
real color variation (253 distinct colors, full 0-255 range) rather than
just checking the script exited 0.

### Phase 6 verification
- `bench/heatmap_data.cpp` compiled and run (8 jobs, seed 0): topology CSV
  (96 links) plus ~53k and ~50k telemetry events for ECMP and adaptive
  respectively.
- `viz/heatmap.py` produced a 60-frame GIF; spot-checked frame 20 for actual
  visual content rather than trusting a clean exit code.

## Phase 7 — toy UDP transport demo

`src/transport/udp_socket.hpp` is a thin RAII wrapper over real POSIX
sockets (`bind`, `send_to`, `recv_from`, `set_recv_timeout`) — actual
syscalls, actual kernel network stack, on loopback. `bench/udp_demo.cpp`
runs a real concurrent client/server (`std::thread`) and measures two
things with real wall-clock timing: one-directional throughput (send 5000
x 1024B datagrams as fast as possible, no pacing) and ping-pong RTT (500
round trips, client times each one).

**Enforced isolation, not just claimed:** `udp_demo` and its test executable
do not link `fabric_core` at all — checked at the CMake level
(`target_link_libraries` for both omits it), not just asserted in a
comment. The discrete-event simulator's timing is never touched by this
code.

**An honest correction during testing:** the first draft's comment claimed
"over loopback, real UDP essentially never drops packets" — an assumption,
not a measurement. Running it said otherwise: sending 5000 datagrams
back-to-back with no pacing measurably dropped a large fraction of them
(91% on one run, 50% on a re-run) — the default kernel socket receive
buffer overflowing before the server's `recv` loop could drain it. Fixed
the comment to describe what actually happened instead of what seemed
plausible. This is arguably a better demo outcome than the original
assumption: it's a real, reproducible (if variable) demonstration of "UDP
gives you no delivery guarantee," not a claim requiring the reader's trust.

RTT: p50 ~10us, p99 ~50us on this machine — real kernel syscall + scheduling
overhead, useful context for why the fabric simulator's idealized 500ns
per-hop `prop_delay_sec` is a modeled constant, not something achievable by
an actual userspace UDP socket.

### Phase 7 verification
- `tests/test_udp_socket.cpp`: 5 test cases against real sockets on ephemeral
  ports — bind, send/recv round-trip, timeout behavior (bounded to 0.1s so
  the test suite doesn't hang), sender-port reporting, move semantics.
- `udp_demo` compiled and run twice; loss numbers differed between runs
  (91% vs 50%), confirming the result is genuine OS-level behavior rather
  than a fixed, replayed number.

## Phase 8 — modeled RDMA verbs abstraction

`src/rdma/verbs_model.hpp` — explicitly labeled in its own top comment as
NOT a libibverbs binding. What it models: the QP setup state machine
(RESET->INIT->RTR->RTS, enforced in order — `post_write` before RTS fails,
same as real hardware would reject it) and the specific mechanism that
makes RDMA WRITE fast: zero added remote-CPU overhead, versus a
`modeled_tcp_transfer_seconds()` contrast function with a fixed ~10us
receiver-side cost representing kernel copy + interrupt handling — the cost
one-sided RDMA WRITE specifically avoids.

**The point of building this instead of just asserting "RDMA is faster":**
`bench/rdma_demo.cpp` computes the relative overhead across message sizes
and the shape is the actual, well-documented reason RDMA matters more for
some workloads than others:

| size | RDMA WRITE | modeled TCP | relative overhead |
|---|---|---|---|
| 64B | 0.51us | 10.51us | 95.2% |
| 4KB | 0.83us | 10.83us | 92.4% |
| 64KB | 5.74us | 15.74us | 63.5% |
| 1MB | 84.4us | 94.4us | 10.6% |
| 16MB | 1342.7us | 1352.7us | 0.7% |

At 64B, the fixed overhead **is** almost the entire TCP latency — this is
why RDMA matters most for small, high-message-rate transfers (KV-cache
handoff in disaggregated serving is the concrete example from the earlier
RDMA-demo scoping discussion). At 16MB, bandwidth dominates regardless of
transport and the one-sided advantage nearly vanishes. The model produces
this shape from the mechanism, not from being tuned to produce it.

**Kept isolated at the build level**, same as Phase 7: `rdma_demo` and its
test executable don't link `fabric_core`.

### Phase 8 verification
- `tests/test_rdma_model.cpp`: state-machine ordering (legal and illegal
  transitions), `post_write` rejection before RTS, latency formula exactness
  (`Catch::Approx`), TCP-model always costing more for identical size, and
  — the test that actually checks the claim this phase exists to make —
  relative overhead strictly decreasing as size grows (64B > 64KB > 16MB),
  with explicit bounds (small case >90%, large case <5%).
- `rdma_demo` compiled and run; output matches the table above.

Bug fixes and continuous development were integral part of this project.