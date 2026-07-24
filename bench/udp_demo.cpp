// Phase 7: a small, honest demo of the lossy, unacknowledged transport a
// training fabric's UDP-based transports actually ride on — real sockets,
// real syscalls, on loopback. Deliberately NOT wired into the discrete-
// event simulator; see src/transport/udp_socket.hpp for why.
//
// Two things measured, both with real wall-clock timing:
//   1. One-directional throughput: how fast can we push N datagrams.
//   2. Ping-pong RTT: client sends, server echoes, client times the round
//      trip — this is a real number, not a simulated one, and it's useful
//      context for the propagation-delay constants used elsewhere in the
//      simulator (src/topology/clos_generator.hpp's prop_delay_sec).
//
// Honesty note: this demo's throughput test sends as fast as possible with
// no pacing or flow control — deliberately, because that's what exposes
// UDP's actual behavior: on this machine, sending 5000 datagrams back-to-back
// over loopback measurably drops a large fraction of them (default socket
// receive buffer overflows before the server's recv loop can drain it).
// That's not a bug in this demo; it's UDP's "unacknowledged, no delivery
// guarantee" property showing up for real, not asserted. Numbers will vary
// by machine/OS socket buffer defaults — that's expected and part of the
// point: unlike the simulator's idealized links, real transport behavior is
// environment-dependent.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <iostream>
#include <thread>
#include <vector>

#include "transport/udp_socket.hpp"

using namespace fabric::transport;
using Clock = std::chrono::steady_clock;

constexpr uint16_t kServerPort = 9999;
constexpr uint16_t kClientPort = 9998;

void run_throughput_test() {
    constexpr int kNumMessages = 5000;
    constexpr size_t kPayloadSize = 1024;

    std::atomic<bool> server_ready{false};
    std::atomic<int> received{0};
    std::atomic<size_t> bytes_received{0};

    std::thread server([&] {
        UdpSocket server_sock;
        if (!server_sock.bind(kServerPort)) {
            std::cerr << "server: bind failed\n";
            return;
        }
        server_sock.set_recv_timeout(2.0);
        server_ready = true;

        std::vector<char> buf(kPayloadSize);
        while (received < kNumMessages) {
            auto n = server_sock.recv_from(buf.data(), buf.size());
            if (!n) break;  // timed out — client must be done or something's wrong
            received++;
            bytes_received += *n;
        }
    });

    while (!server_ready) std::this_thread::sleep_for(std::chrono::milliseconds(1));

    UdpSocket client_sock;
    client_sock.bind(kClientPort);
    std::vector<char> payload(kPayloadSize, 'x');

    auto start = Clock::now();
    for (int i = 0; i < kNumMessages; ++i) {
        client_sock.send_to("127.0.0.1", kServerPort, payload.data(), payload.size());
    }
    // Give the server a moment to drain its socket buffer.
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    auto end = Clock::now();

    server.join();

    double elapsed_sec = std::chrono::duration<double>(end - start).count();
    double throughput_mbps = (bytes_received * 8.0 / 1e6) / elapsed_sec;

    std::cout << "=== Throughput test ===\n";
    std::cout << "sent " << kNumMessages << " x " << kPayloadSize << "B, received "
              << received.load() << " (" << bytes_received.load() << " bytes) in "
              << elapsed_sec * 1000 << " ms\n";
    std::cout << "throughput: " << throughput_mbps << " Mbps\n";
    if (received.load() < kNumMessages) {
        std::cout << "note: " << (kNumMessages - received.load())
                  << " datagrams did not arrive — real UDP has no delivery guarantee, "
                     "even on loopback under load (kernel socket buffer can overflow)\n";
    }
    std::cout << "\n";
}

void run_latency_test() {
    constexpr int kNumPings = 500;

    std::atomic<bool> server_ready{false};
    std::atomic<bool> stop{false};

    std::thread server([&] {
        UdpSocket server_sock;
        server_sock.bind(kServerPort + 1);
        server_sock.set_recv_timeout(0.1);
        server_ready = true;

        char buf[64];
        while (!stop) {
            uint16_t from_port;
            auto n = server_sock.recv_from(buf, sizeof(buf), &from_port);
            if (n) server_sock.send_to("127.0.0.1", from_port, buf, *n);  // echo
        }
    });

    while (!server_ready) std::this_thread::sleep_for(std::chrono::milliseconds(1));

    UdpSocket client_sock;
    client_sock.bind(kClientPort + 1);
    client_sock.set_recv_timeout(0.5);

    std::vector<double> rtts_us;
    char ping[8] = "ping";
    char pong[64];

    for (int i = 0; i < kNumPings; ++i) {
        auto t0 = Clock::now();
        client_sock.send_to("127.0.0.1", kServerPort + 1, ping, sizeof(ping));
        auto n = client_sock.recv_from(pong, sizeof(pong));
        auto t1 = Clock::now();
        if (n) {
            rtts_us.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
        }
    }

    stop = true;
    server.join();

    std::sort(rtts_us.begin(), rtts_us.end());
    std::cout << "=== Ping-pong RTT test ===\n";
    std::cout << "completed " << rtts_us.size() << "/" << kNumPings << " round trips\n";
    if (!rtts_us.empty()) {
        auto pct = [&](double p) { return rtts_us[static_cast<size_t>(p * (rtts_us.size() - 1))]; };
        std::cout << "RTT p50: " << pct(0.50) << " us   p99: " << pct(0.99)
                  << " us   min: " << rtts_us.front() << " us\n";
        std::cout << "(for context: the simulator's prop_delay_sec models 500ns = 0.5us "
                     "one-way per hop in the fabric itself — real loopback UDP RTT here "
                     "includes actual kernel syscall + scheduling overhead, which is why "
                     "it's orders of magnitude higher than the simulator's idealized hop "
                     "latency)\n";
    }
}

int main() {
    run_throughput_test();
    run_latency_test();
    return 0;
}