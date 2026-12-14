#include "dronesim/udp_socket.hpp"

#include <winsock2.h>

#include <stdexcept>
#include <system_error>

namespace dronesim {

namespace {

[[noreturn]] void throw_winsock_error(int code, const char* what) {
    throw std::system_error(code, std::system_category(), what);
}

// 127.0.0.1:port in the form Winsock expects. Addresses and ports are
// big-endian ("network byte order"): htonl and htons convert to it.
sockaddr_in loopback_address(std::uint16_t port) {
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(port);
    return address;
}

}  // namespace

WinsockSession::WinsockSession() {
    WSADATA data{};
    const int error = WSAStartup(MAKEWORD(2, 2), &data);
    if (error != 0) throw_winsock_error(error, "WSAStartup");
}

WinsockSession::~WinsockSession() { WSACleanup(); }

UdpSocket::UdpSocket(std::uint16_t port) : handle_(socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)) {
    if(handle_ == INVALID_SOCKET) throw_winsock_error(WSAGetLastError(), "socket");
    sockaddr_in address = loopback_address(port);
    if(bind(handle_, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR) {
        const int error = WSAGetLastError();
        closesocket(handle_);
        throw_winsock_error(error, "bind");
    }
    int length = sizeof(address);
    if(getsockname(handle_, reinterpret_cast<sockaddr*>(&address), &length) == SOCKET_ERROR) {
        const int error = WSAGetLastError();
        closesocket(handle_);
        throw_winsock_error(error, "getsockname");
    }
    local_port_ = ntohs(address.sin_port);
}

UdpSocket::~UdpSocket() {
    closesocket(handle_);
}

void UdpSocket::send_to(std::uint16_t port, const std::uint8_t* data, std::size_t size) {
    const sockaddr_in address = loopback_address(port);
    const int sent = sendto(handle_, reinterpret_cast<const char*>(data), static_cast<int>(size), 0, reinterpret_cast<const sockaddr*>(&address), sizeof(address));
    if(sent == SOCKET_ERROR) throw_winsock_error(WSAGetLastError(), "sendto");
}

std::optional<std::size_t> UdpSocket::receive(std::uint8_t* buffer, std::size_t capacity, std::chrono::milliseconds timeout) {
    fd_set readable;
    FD_ZERO(&readable);
    FD_SET(handle_, &readable);
    timeval wait{};
    wait.tv_sec = static_cast<long>(timeout.count() / 1000);
    wait.tv_usec = static_cast<long>(timeout.count() % 1000 * 1000);
    const int ready = select(0, &readable, nullptr, nullptr, &wait);
    if(ready == SOCKET_ERROR) throw_winsock_error(WSAGetLastError(), "select");
    if (ready == 0) return std::nullopt;
    const int received = recvfrom(handle_, reinterpret_cast<char*>(buffer), static_cast<int>(capacity), 0, nullptr, nullptr);
    if (received == SOCKET_ERROR) {
        const int error = WSAGetLastError();
        if (error == WSAEMSGSIZE) return capacity;
        throw_winsock_error(error, "recvfrom");
    }
    return static_cast<std::size_t>(received);
}

}  // namespace dronesim
