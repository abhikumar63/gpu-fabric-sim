// Phase 8: demonstrates the modeled RDMA verbs abstraction and makes the
// "RDMA is faster because it's one-sided" claim numeric rather than
// asserted. See src/rdma/verbs_model.hpp for what is and isn't modeled —
// short version: this is not real RDMA, it's a mechanism-accurate cost
// model, kept deliberately isolated from the discrete-event simulator core.
#include <iomanip>
#include <iostream>
#include <vector>

#include "rdma/verbs_model.hpp"

using namespace fabric::rdma;

int main() {
    constexpr double kBandwidthBps = 100e9;   // 100 Gbps, typical RDMA NIC
    constexpr double kLinkLatencySec = 500e-9;  // 500ns, matches the fabric sim's prop_delay_sec

    std::cout << "=== RDMA WRITE setup: QP state machine ===\n";
    QueuePair qp(/*qp_num=*/1, kBandwidthBps, kLinkLatencySec);
    MemoryRegion mr{/*addr=*/0x1000, /*length=*/1 << 20, /*lkey=*/1, /*rkey=*/2};

    std::cout << "post_write before reaching RTS: ";
    auto premature = qp.post_write(mr, 0x2000, mr.rkey, 4096);
    std::cout << (premature.success ? "succeeded (BUG)" : "correctly rejected") << "\n";

    std::cout << "transition Reset->RTR (skipping Init, illegal): "
              << (qp.transition(QPState::RTR) ? "succeeded (BUG)" : "correctly rejected") << "\n";
    std::cout << "transition Reset->Init: " << (qp.transition(QPState::Init) ? "ok" : "FAILED") << "\n";
    std::cout << "transition Init->RTR: " << (qp.transition(QPState::RTR) ? "ok" : "FAILED") << "\n";
    std::cout << "transition RTR->RTS: " << (qp.transition(QPState::RTS) ? "ok" : "FAILED") << "\n\n";

    std::cout << "=== RDMA WRITE vs modeled TCP transfer, by message size ===\n";
    std::cout << "(same link: " << kBandwidthBps / 1e9 << " Gbps, "
              << kLinkLatencySec * 1e9 << "ns propagation)\n\n";

    std::vector<uint32_t> sizes = {64, 256, 4096, 65536, 1 << 20, 16 << 20};

    std::cout << std::left << std::setw(12) << "size" << std::setw(16) << "RDMA WRITE"
              << std::setw(16) << "modeled TCP" << std::setw(14) << "TCP overhead"
              << "relative overhead\n";

    for (uint32_t size : sizes) {
        auto wc = qp.post_write(mr, 0x2000, mr.rkey, size);
        double tcp_sec = modeled_tcp_transfer_seconds(size, kBandwidthBps, kLinkLatencySec);
        double overhead_us = (tcp_sec - wc.latency_seconds) * 1e6;
        double relative_pct = 100.0 * (tcp_sec - wc.latency_seconds) / tcp_sec;

        auto fmt_size = [](uint32_t s) {
            if (s >= (1 << 20)) return std::to_string(s / (1 << 20)) + "MB";
            if (s >= 1024) return std::to_string(s / 1024) + "KB";
            return std::to_string(s) + "B";
        };

        std::cout << std::left << std::setw(12) << fmt_size(size) << std::setw(16)
                  << (std::to_string(wc.latency_seconds * 1e6) + "us") << std::setw(16)
                  << (std::to_string(tcp_sec * 1e6) + "us") << std::setw(14)
                  << (std::to_string(overhead_us) + "us") << relative_pct << "%\n";
    }

    std::cout << "\nThe mechanism, quantified: fixed ~10us receiver-side overhead is roughly "
                 "everything for a 64B message and roughly nothing for a 16MB one — this is why "
                 "RDMA's advantage is largest for small, high-message-rate transfers (e.g. "
                 "KV-cache handoff in disaggregated serving) and smaller for bulk transfers "
                 "where bandwidth dominates the latency regardless of transport.\n";

    return 0;
}