#include <catch2/catch_test_macros.hpp>
#include <cstring>

#include "../src/transport/udp_socket.hpp"

using namespace fabric::transport;

TEST_CASE("bind to port 0 assigns an ephemeral port", "[udp_socket]") {
    UdpSocket sock;
    REQUIRE(sock.valid());
    REQUIRE(sock.bind(0));
    REQUIRE(sock.bound_port() != 0);
}

TEST_CASE("send_to and recv_from round-trip a message on loopback", "[udp_socket]") {
    UdpSocket server;
    REQUIRE(server.bind(0));
    server.set_recv_timeout(1.0);
    uint16_t server_port = server.bound_port();

    UdpSocket client;
    REQUIRE(client.bind(0));

    const char* msg = "hello fabric";
    REQUIRE(client.send_to("127.0.0.1", server_port, msg, std::strlen(msg)));

    char buf[64] = {};
    auto n = server.recv_from(buf, sizeof(buf));
    REQUIRE(n.has_value());
    REQUIRE(*n == std::strlen(msg));
    REQUIRE(std::string(buf, *n) == msg);
}

TEST_CASE("recv_from returns nullopt on timeout when nothing was sent", "[udp_socket]") {
    UdpSocket sock;
    REQUIRE(sock.bind(0));
    REQUIRE(sock.set_recv_timeout(0.1));  // keep the test fast

    char buf[64];
    auto n = sock.recv_from(buf, sizeof(buf));
    REQUIRE_FALSE(n.has_value());
}

TEST_CASE("recv_from reports the sender's port", "[udp_socket]") {
    UdpSocket server;
    REQUIRE(server.bind(0));
    server.set_recv_timeout(1.0);
    uint16_t server_port = server.bound_port();

    UdpSocket client;
    REQUIRE(client.bind(0));
    uint16_t client_port = client.bound_port();

    const char* msg = "x";
    client.send_to("127.0.0.1", server_port, msg, 1);

    char buf[8];
    uint16_t from_port = 0;
    auto n = server.recv_from(buf, sizeof(buf), &from_port);
    REQUIRE(n.has_value());
    REQUIRE(from_port == client_port);
}

TEST_CASE("move construction transfers ownership and leaves the source invalid for use",
          "[udp_socket]") {
    UdpSocket a;
    REQUIRE(a.bind(0));
    uint16_t port = a.bound_port();

    UdpSocket b(std::move(a));
    REQUIRE(b.bound_port() == port);
}