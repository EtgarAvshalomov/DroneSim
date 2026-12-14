#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace dronesim {

// Keeps Winsock loaded while an object of this class exists (RAII).
// Windows counts the WSAStartup calls, so several objects can coexist.
class WinsockSession {
public:
    WinsockSession();
    ~WinsockSession();

    WinsockSession(const WinsockSession&) = delete;
    WinsockSession& operator=(const WinsockSession&) = delete;
};

// A UDP socket on this computer (127.0.0.1). RAII: the constructor opens the
// socket, the destructor closes it.
//
// UDP sends separate datagrams: one send_to() is one receive(), never half of
// one or two joined together. Nothing promises that a datagram arrives, and
// sending to a port nobody listens on is not an error.
//
// Operating system errors are thrown as std::system_error with the Winsock
// error code.
//
// winsock2.h is included only in the .cpp, so the rest of the code does not
// depend on it.
class UdpSocket {
public:
    // Opens a socket bound to 127.0.0.1:port. With port 0 the system picks a
    // free port; local_port() tells which. Throws if the port is in use.
    explicit UdpSocket(std::uint16_t port = 0);
    ~UdpSocket();

    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;

    std::uint16_t local_port() const { return local_port_; }

    // Sends one datagram to 127.0.0.1:port.
    void send_to(std::uint16_t port, const std::uint8_t* data, std::size_t size);

    // Waits up to `timeout` for one datagram and copies it into `buffer`.
    // Returns its size, or nullopt if nothing arrived in time. A size of 0 is
    // a valid, empty datagram.
    // A datagram longer than `capacity` is cut and `capacity` is returned, so
    // use a buffer larger than the longest valid packet to notice long ones.
    std::optional<std::size_t> receive(std::uint8_t* buffer, std::size_t capacity,
                                       std::chrono::milliseconds timeout);

private:
    WinsockSession session_;    // first member: created before the socket, destroyed after it
    std::uintptr_t handle_;     // a SOCKET
    std::uint16_t local_port_{0};
};

}  // namespace dronesim
