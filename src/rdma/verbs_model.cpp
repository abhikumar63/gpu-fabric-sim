#include "verbs_model.hpp"

namespace fabric::rdma {

QueuePair::QueuePair(uint32_t qp_num, double link_bandwidth_bps, double link_latency_sec)
    : qp_num_(qp_num), bandwidth_bps_(link_bandwidth_bps), latency_sec_(link_latency_sec) {}

bool QueuePair::transition(QPState next) {
    // Real RDMA QP setup is strictly ordered: RESET -> INIT -> RTR -> RTS.
    // Modeling that ordering here, not just a single "connect" flag,
    // because the ordering IS the mechanism real verbs code has to get
    // right (and a common source of real-world setup bugs).
    bool legal = (state_ == QPState::Reset && next == QPState::Init) ||
                 (state_ == QPState::Init && next == QPState::RTR) ||
                 (state_ == QPState::RTR && next == QPState::RTS);
    if (!legal) return false;
    state_ = next;
    return true;
}

WorkCompletion QueuePair::post_write(const MemoryRegion& /*local_mr*/, uint64_t /*remote_addr*/,
                                      uint32_t /*rkey*/, uint32_t length) {
    if (state_ != QPState::RTS) {
        return WorkCompletion{/*success=*/false, /*latency_seconds=*/0.0, /*bytes=*/0};
    }
    double latency = (static_cast<double>(length) * 8.0) / bandwidth_bps_ + latency_sec_;
    return WorkCompletion{/*success=*/true, latency, length};
}

double modeled_tcp_transfer_seconds(uint32_t length, double bandwidth_bps, double link_latency_sec,
                                     double receiver_cpu_overhead_sec) {
    return (static_cast<double>(length) * 8.0) / bandwidth_bps + link_latency_sec +
           receiver_cpu_overhead_sec;
}

}  // namespace fabric::rdma