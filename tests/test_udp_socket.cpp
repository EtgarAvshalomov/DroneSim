#include <windows.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <system_error>
#include <thread>
#include <type_traits>

#include "check.h"
#include "dronesim/packet.hpp"
#include "dronesim/udp_socket.hpp"

using namespace dronesim;
using std::chrono::milliseconds;
using Clock = std::chrono::steady_clock;

static_assert(!std::is_copy_constructible_v<UdpSocket>, "two owners would close the socket twice");
static_assert(!std::is_copy_assignable_v<UdpSocket>, "two owners would close the socket twice");

static const milliseconds kLong{2000};  // far more than a datagram needs on one computer

using Buffer = std::array<std::uint8_t, 64>;

static DWORD open_handles() {
    DWORD count = 0;
    GetProcessHandleCount(GetCurrentProcess(), &count);
    return count;
}

static bool opening_throws(std::uint16_t port) {
    try {
        UdpSocket s(port);
    } catch (const std::system_error&) {
        return true;
    }
    return false;
}

// ---- opening and closing ----

static void test_port_zero_picks_free_ports() {
    UdpSocket a;
    UdpSocket b;
    CHECK(a.local_port() != 0);
    CHECK(b.local_port() != 0);
    CHECK(a.local_port() != b.local_port());
}

static void test_port_in_use_throws() {
    UdpSocket a;
    CHECK(opening_throws(a.local_port()));
}

static void test_destructor_frees_the_port() {
    // Ending the last session closes every socket, which would hide a leak.
    WinsockSession keep_winsock_loaded;
    std::uint16_t port = 0;
    {
        UdpSocket a;
        port = a.local_port();
    }
    CHECK(!opening_throws(port));
}

static void test_opens_the_requested_port() {
    std::uint16_t port = 0;
    {
        UdpSocket a;
        port = a.local_port();
    }
    UdpSocket b(port);
    CHECK(b.local_port() == port);
}

static void test_failed_open_does_not_leak_the_socket() {
    UdpSocket a;
    opening_throws(a.local_port());  // let Windows load whatever it loads once
    const DWORD before = open_handles();
    for (int i = 0; i < 200; ++i) CHECK(opening_throws(a.local_port()));
    CHECK(open_handles() < before + 50);
}

// ---- sending and receiving ----

static void test_packet_arrives_unchanged() {
    UdpSocket receiver;
    UdpSocket sender;
    Message m{};
    m.seq = 0xBEEF;
    m.battery_pct = 77;
    const PacketBytes packet = pack(m);
    sender.send_to(receiver.local_port(), packet.data(), packet.size());

    Buffer buffer{};
    const std::optional<std::size_t> size = receiver.receive(buffer.data(), buffer.size(), kLong);
    CHECK(size == kPacketSize);
    if (!size) return;
    const UnpackResult r = unpack(buffer.data(), *size);
    CHECK(r.status == UnpackStatus::Ok);
    CHECK(r.message.seq == 0xBEEF);
    CHECK(r.message.battery_pct == 77);
}

static void test_datagrams_are_not_joined() {
    UdpSocket receiver;
    UdpSocket sender;
    const std::array<std::uint8_t, 5> data{1, 2, 3, 4, 5};
    sender.send_to(receiver.local_port(), data.data(), 2);
    sender.send_to(receiver.local_port(), data.data(), 5);

    Buffer buffer{};
    CHECK(receiver.receive(buffer.data(), buffer.size(), kLong) == std::size_t{2});
    CHECK(receiver.receive(buffer.data(), buffer.size(), kLong) == std::size_t{5});
    CHECK(buffer[4] == 5);
}

static void test_empty_datagram_is_not_a_timeout() {
    UdpSocket receiver;
    UdpSocket sender;
    const std::uint8_t unused = 0;
    sender.send_to(receiver.local_port(), &unused, 0);
    Buffer buffer{};
    const std::optional<std::size_t> size = receiver.receive(buffer.data(), buffer.size(), kLong);
    CHECK(size.has_value());
    CHECK(size == std::size_t{0});
}

static void test_long_datagram_is_cut_to_the_buffer() {
    UdpSocket receiver;
    UdpSocket sender;
    std::array<std::uint8_t, 100> data{};
    data.fill(7);
    sender.send_to(receiver.local_port(), data.data(), data.size());
    sender.send_to(receiver.local_port(), data.data(), 3);

    std::array<std::uint8_t, 21> buffer{};
    CHECK(receiver.receive(buffer.data(), 20, kLong) == std::size_t{20});
    CHECK(buffer[19] == 7);
    CHECK(buffer[20] == 0);  // nothing written past the capacity
    CHECK(receiver.receive(buffer.data(), 20, kLong) == std::size_t{3});  // the rest is gone
}

static void test_sending_to_a_closed_port_is_not_an_error() {
    std::uint16_t closed_port = 0;
    {
        UdpSocket temporary;
        closed_port = temporary.local_port();
    }
    UdpSocket sender;
    const std::uint8_t byte = 1;
    bool threw = false;
    try {
        for (int i = 0; i < 20; ++i) sender.send_to(closed_port, &byte, 1);
    } catch (const std::system_error&) {
        threw = true;
    }
    CHECK(!threw);
}

static void test_failed_send_throws() {
    UdpSocket receiver;
    UdpSocket sender;
    static const std::array<std::uint8_t, 70000> data{};  // a UDP datagram holds at most 65507 bytes
    bool threw = false;
    try {
        sender.send_to(receiver.local_port(), data.data(), data.size());
    } catch (const std::system_error&) {
        threw = true;
    }
    CHECK(threw);
}

// ---- timeout ----

static milliseconds time_empty_receive(milliseconds timeout) {
    UdpSocket receiver;
    Buffer buffer{};
    const Clock::time_point start = Clock::now();
    CHECK(!receiver.receive(buffer.data(), buffer.size(), timeout).has_value());
    return std::chrono::duration_cast<milliseconds>(Clock::now() - start);
}

static void test_receive_times_out() {
    const milliseconds waited = time_empty_receive(milliseconds(100));
    CHECK(waited >= milliseconds(80));
    CHECK(waited < milliseconds(1000));
}

static void test_timeout_longer_than_a_second() {
    const milliseconds waited = time_empty_receive(milliseconds(1300));
    CHECK(waited >= milliseconds(1250));
    CHECK(waited < milliseconds(2500));
}

static void test_zero_timeout_returns_at_once() {
    CHECK(time_empty_receive(milliseconds(0)) < milliseconds(80));
}

static void test_receive_wakes_up_when_a_datagram_arrives() {
    UdpSocket receiver;
    const std::uint16_t port = receiver.local_port();
    std::thread sending([port] {
        std::this_thread::sleep_for(milliseconds(50));
        UdpSocket sender;
        const std::uint8_t byte = 42;
        sender.send_to(port, &byte, 1);
    });
    Buffer buffer{};
    const Clock::time_point start = Clock::now();
    CHECK(receiver.receive(buffer.data(), buffer.size(), milliseconds(5000)) == std::size_t{1});
    CHECK(Clock::now() - start < milliseconds(2500));
    CHECK(buffer[0] == 42);
    sending.join();
}

int main() {
    RUN(test_port_zero_picks_free_ports);
    RUN(test_port_in_use_throws);
    RUN(test_destructor_frees_the_port);
    RUN(test_opens_the_requested_port);
    RUN(test_failed_open_does_not_leak_the_socket);
    RUN(test_packet_arrives_unchanged);
    RUN(test_datagrams_are_not_joined);
    RUN(test_empty_datagram_is_not_a_timeout);
    RUN(test_long_datagram_is_cut_to_the_buffer);
    RUN(test_sending_to_a_closed_port_is_not_an_error);
    RUN(test_failed_send_throws);
    RUN(test_receive_times_out);
    RUN(test_timeout_longer_than_a_second);
    RUN(test_zero_timeout_returns_at_once);
    RUN(test_receive_wakes_up_when_a_datagram_arrives);
    return finish();
}
