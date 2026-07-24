#pragma once
#include <cstdint>
#include <optional>
#include <string>

namespace fabric::transport {

// A thin RAII wrapper over a real POSIX UDP socket. This is genuine
// kernel-mediated transport — actual syscalls, actual loopback network
// stack — deliberately kept separate from the discrete-event simulator
// core (see docs/architecture.md: "transport/ is a sibling to, not a
// dependency of, the simulator core"). It exists to demonstrate real
// transport-layer mechanics (unordered, unacknowledged delivery, explicit
// send/recv syscalls) rather than to feed timing into the fabric sim.
//
// macOS/Linux only (POSIX sockets). Not thread-safe; one thread per socket.
class UdpSocket {
public:
    UdpSocket();
    ~UdpSocket();

    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;
    UdpSocket(UdpSocket&& other) noexcept;
    UdpSocket& operator=(UdpSocket&& other) noexcept;

    // Binds to 127.0.0.1:port. port=0 lets the OS assign an ephemeral port
    // — use bound_port() afterward to find out which one.
    bool bind(uint16_t port);
    uint16_t bound_port() const;

    // Sets a receive timeout so recv_from() can't block forever — real UDP
    // has no delivery guarantee, so a caller MUST be prepared for "nothing
    // arrived," not just "arrived out of order."
    bool set_recv_timeout(double seconds);

    bool send_to(const std::string& dest_ip, uint16_t dest_port, const void* data, size_t len);

    // Returns the number of bytes received, or nullopt on timeout/error.
    // out_from_port, if non-null, is set to the sender's port.
    std::optional<size_t> recv_from(void* buffer, size_t max_len, uint16_t* out_from_port = nullptr);

    bool valid() const { return fd_ >= 0; }

private:
    int fd_ = -1;
};

}  // namespace fabric::transport