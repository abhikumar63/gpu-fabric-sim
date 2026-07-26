#pragma once
#include <cstdint>

namespace fabric::rdma {

// A MODELED abstraction of RDMA verbs semantics. This is NOT a libibverbs
// binding and performs no real RDMA — there is no real NIC, no real queue
// pair, no real one-sided memory access here. What it models is the
// MECHANISM closely enough to make "why is RDMA WRITE faster than a TCP
// send for the same bytes" a computed, inspectable answer instead of an
// assertion: real RDMA WRITE is one-sided (the remote CPU is never
// interrupted, never copies the payload, never schedules a receiving
// process) — that's the actual source of its latency and CPU-utilization
// advantage, not "it's a newer protocol." This model makes that mechanism
// visible by giving RDMA WRITE zero added remote-side overhead and giving
// the contrasting modeled TCP transfer a nonzero one, and lets you see how
// that overhead's relative importance shrinks as message size grows (the
// real, well-documented reason RDMA's advantage is largest for small,
// high-message-rate transfers — e.g. KV-cache handoff in a disaggregated
// serving system — and smaller for large bulk transfers where bandwidth
// dominates).
//
// For actual RDMA (real ibv_* calls against a NIC or Soft-RoCE), see the
// separate RDMA verbs micro-demo project — that one proves the verbs-level
// mechanics; this one proves the design reasoning is quantifiable.

enum class QPState { Reset, Init, RTR, RTS };  // Ready-to-Receive, Ready-to-Send

struct MemoryRegion {
    uint64_t addr;
    uint32_t length;
    uint32_t lkey;  // local access key
    uint32_t rkey;  // remote access key — what a peer needs to target this MR directly
};

struct WorkCompletion {
    bool success;
    double latency_seconds;
    uint32_t bytes_transferred;
};

// A modeled queue pair bound to one link's bandwidth/latency. Real RDMA
// requires an explicit RESET -> INIT -> RTR -> RTS transition sequence
// before any work request can be posted; that's modeled here (transition()
// enforces the legal order) so the setup complexity is visible rather than
// hidden behind a single connect() call — a QP that skips straight to
// posting a WRITE without reaching RTS fails, same as real hardware would
// reject it.
class QueuePair {
public:
    QueuePair(uint32_t qp_num, double link_bandwidth_bps, double link_latency_sec);

    uint32_t qp_num() const { return qp_num_; }
    QPState state() const { return state_; }
    bool transition(QPState next);  // false on an illegal (out-of-order) transition

    // One-sided RDMA WRITE: modeled cost = payload/bandwidth + link
    // latency, with NO added remote-CPU overhead — this is the mechanism,
    // not a label. Fails (success=false, zero latency charged) if the QP
    // hasn't reached RTS.
    WorkCompletion post_write(const MemoryRegion& local_mr, uint64_t remote_addr, uint32_t rkey,
                               uint32_t length);

private:
    uint32_t qp_num_;
    double bandwidth_bps_;
    double latency_sec_;
    QPState state_ = QPState::Reset;
};

// For contrast: a modeled TCP-style transfer over the identical physical
// link (same bandwidth/latency), with an added fixed overhead representing
// the receiving side's kernel copy + interrupt/context-switch cost — the
// specific cost RDMA WRITE's one-sidedness avoids. The default overhead
// (10us) is a modeling parameter in the right order of magnitude per
// published kernel-bypass literature, not a measurement this project made.
double modeled_tcp_transfer_seconds(uint32_t length, double bandwidth_bps, double link_latency_sec,
                                     double receiver_cpu_overhead_sec = 10e-6);

}  // namespace fabric::rdma