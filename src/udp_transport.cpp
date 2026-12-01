#include "doip_uds/udp_transport.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using SocketHandle = SOCKET;
constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;
#else
#include <arpa/inet.h>
#include <cerrno>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
using SocketHandle = int;
constexpr SocketHandle kInvalidSocket = -1;
#endif

namespace doip_uds {
namespace {

constexpr std::size_t kMaximumUdpPayloadSize = 65507;
constexpr auto kReceivePollInterval = std::chrono::milliseconds(100);

int last_socket_error() noexcept {
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}

void throw_socket_error(const char* operation, int error) {
    throw std::system_error(error, std::system_category(), operation);
}

void close_socket(SocketHandle socket) noexcept {
    if (socket == kInvalidSocket) {
        return;
    }
#ifdef _WIN32
    closesocket(socket);
#else
    close(socket);
#endif
}

}  // namespace

struct UdpListener::Impl {
    SocketHandle socket{kInvalidSocket};
    std::uint16_t bound_port{};
    std::atomic<bool> stopped{false};
    bool pin_source{false};
    in_addr source_address{};
#ifdef _WIN32
    bool winsock_started{false};
    LPFN_WSASENDMSG send_message{nullptr};
#endif

    ~Impl() {
        close_socket(socket);
#ifdef _WIN32
        if (winsock_started) {
            WSACleanup();
        }
#endif
    }

    void open(const std::string& bind_address,
              std::uint16_t requested_port,
              const std::string& source_address_text) {
#ifdef _WIN32
        WSADATA data{};
        const int startup_result = WSAStartup(MAKEWORD(2, 2), &data);
        if (startup_result != 0) {
            throw_socket_error("WSAStartup", startup_result);
        }
        winsock_started = true;
#endif

        socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (socket == kInvalidSocket) {
            throw_socket_error("socket", last_socket_error());
        }

#ifdef _WIN32
        const char broadcast_enabled = 1;
        if (setsockopt(socket,
                       SOL_SOCKET,
                       SO_BROADCAST,
                       &broadcast_enabled,
                       sizeof(broadcast_enabled)) != 0) {
#else
        const int broadcast_enabled = 1;
        if (setsockopt(socket,
                       SOL_SOCKET,
                       SO_BROADCAST,
                       &broadcast_enabled,
                       static_cast<socklen_t>(sizeof(broadcast_enabled))) != 0) {
#endif
            throw_socket_error("setsockopt(SO_BROADCAST)", last_socket_error());
        }

        if (!source_address_text.empty() && source_address_text != "0.0.0.0") {
            if (inet_pton(AF_INET, source_address_text.c_str(), &source_address) != 1) {
                throw std::invalid_argument("source address must be a valid IPv4 address");
            }
            pin_source = true;
#ifdef _WIN32
            const DWORD packet_info = 1;
            if (setsockopt(socket,
                           IPPROTO_IP,
                           IP_PKTINFO,
                           reinterpret_cast<const char*>(&packet_info),
                           sizeof(packet_info)) != 0) {
                throw_socket_error("setsockopt(IP_PKTINFO)", last_socket_error());
            }
            GUID send_message_id = WSAID_WSASENDMSG;
            DWORD ioctl_bytes = 0;
            if (WSAIoctl(socket,
                         SIO_GET_EXTENSION_FUNCTION_POINTER,
                         &send_message_id,
                         sizeof(send_message_id),
                         &send_message,
                         sizeof(send_message),
                         &ioctl_bytes,
                         nullptr,
                         nullptr) != 0) {
                throw_socket_error("WSAIoctl(WSASendMsg)", last_socket_error());
            }
#else
            const int packet_info = 1;
            if (setsockopt(socket,
                           IPPROTO_IP,
                           IP_PKTINFO,
                           &packet_info,
                           static_cast<socklen_t>(sizeof(packet_info))) != 0) {
                throw_socket_error("setsockopt(IP_PKTINFO)", last_socket_error());
            }
#endif
        }

        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(requested_port);
        const int parse_result =
            inet_pton(AF_INET, bind_address.c_str(), &address.sin_addr);
        if (parse_result != 1) {
            throw std::invalid_argument("bind address must be a valid IPv4 address");
        }

        if (::bind(socket, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0) {
            throw_socket_error("bind", last_socket_error());
        }

        sockaddr_in local_address{};
#ifdef _WIN32
        int address_size = sizeof(local_address);
#else
        socklen_t address_size = sizeof(local_address);
#endif
        if (getsockname(socket, reinterpret_cast<sockaddr*>(&local_address), &address_size) != 0) {
            throw_socket_error("getsockname", last_socket_error());
        }
        bound_port = ntohs(local_address.sin_port);
    }

    std::optional<UdpDatagram> receive(std::optional<std::chrono::milliseconds> timeout_duration) {
        std::vector<std::uint8_t> payload(kMaximumUdpPayloadSize);
        const auto deadline = timeout_duration
                                  ? std::optional(std::chrono::steady_clock::now() +
                                                  *timeout_duration)
                                  : std::nullopt;
        while (!stopped.load()) {
            fd_set read_set;
            FD_ZERO(&read_set);
            FD_SET(socket, &read_set);
            timeval timeout{};
            auto wait_duration = kReceivePollInterval;
            if (deadline) {
                const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                    *deadline - std::chrono::steady_clock::now());
                wait_duration = std::max(std::chrono::milliseconds::zero(),
                                          std::min(wait_duration, remaining));
            }
            timeout.tv_sec = static_cast<long>(wait_duration.count() / 1000);
            timeout.tv_usec = static_cast<long>((wait_duration.count() % 1000) * 1000);

#ifdef _WIN32
            const int ready = select(0, &read_set, nullptr, nullptr, &timeout);
#else
            const int ready = select(socket + 1, &read_set, nullptr, nullptr, &timeout);
#endif
            if (ready == 0) {
                if (deadline && std::chrono::steady_clock::now() >= *deadline) {
                    return std::nullopt;
                }
                continue;
            }
            if (ready < 0) {
#ifndef _WIN32
                if (errno == EINTR) {
                    continue;
                }
#endif
                throw_socket_error("select", last_socket_error());
            }
            if (stopped.load()) {
                return std::nullopt;
            }

            sockaddr_in sender{};
#ifdef _WIN32
            int sender_size = sizeof(sender);
            const int received = recvfrom(socket,
                                          reinterpret_cast<char*>(payload.data()),
                                          static_cast<int>(payload.size()),
                                          0,
                                          reinterpret_cast<sockaddr*>(&sender),
                                          &sender_size);
#else
            socklen_t sender_size = sizeof(sender);
            const auto received = recvfrom(socket,
                                           payload.data(),
                                           payload.size(),
                                           0,
                                           reinterpret_cast<sockaddr*>(&sender),
                                           &sender_size);
#endif
            if (received < 0) {
                const int error = last_socket_error();
#ifndef _WIN32
                if (error == EINTR) {
                    continue;
                }
#endif
                throw_socket_error("recvfrom", error);
            }

            char sender_address[INET_ADDRSTRLEN]{};
            if (inet_ntop(AF_INET, &sender.sin_addr, sender_address, sizeof(sender_address)) ==
                nullptr) {
                throw_socket_error("inet_ntop", last_socket_error());
            }
            payload.resize(static_cast<std::size_t>(received));
            return UdpDatagram{std::move(payload), sender_address, ntohs(sender.sin_port)};
        }
        return std::nullopt;
    }

    void send_to(const std::string& destination_address,
                 std::uint16_t destination_port,
                 const std::vector<std::uint8_t>& payload) {
        if (payload.size() > kMaximumUdpPayloadSize) {
            throw std::invalid_argument("UDP payload exceeds the maximum IPv4 datagram size");
        }

        sockaddr_in destination{};
        destination.sin_family = AF_INET;
        destination.sin_port = htons(destination_port);
        if (inet_pton(AF_INET, destination_address.c_str(), &destination.sin_addr) != 1) {
            throw std::invalid_argument("destination address must be a valid IPv4 address");
        }

        if (pin_source) {
            send_from_source(destination, payload);
            return;
        }

#ifdef _WIN32
        const int sent = ::sendto(socket,
                                  reinterpret_cast<const char*>(payload.data()),
                                  static_cast<int>(payload.size()),
                                  0,
                                  reinterpret_cast<const sockaddr*>(&destination),
                                  sizeof(destination));
#else
        const auto sent = ::sendto(socket,
                                   payload.data(),
                                   payload.size(),
                                   0,
                                   reinterpret_cast<const sockaddr*>(&destination),
                                   sizeof(destination));
#endif
        if (sent < 0 || static_cast<std::size_t>(sent) != payload.size()) {
            throw_socket_error("sendto", last_socket_error());
        }
    }

    void send_from_source(const sockaddr_in& destination,
                          const std::vector<std::uint8_t>& payload) {
#ifdef _WIN32
        WSABUF buffer{};
        buffer.buf = reinterpret_cast<char*>(const_cast<std::uint8_t*>(payload.data()));
        buffer.len = static_cast<ULONG>(payload.size());
        alignas(WSACMSGHDR) char control[WSA_CMSG_SPACE(sizeof(in_pktinfo))];
        std::memset(control, 0, sizeof(control));
        WSAMSG message{};
        message.name = reinterpret_cast<sockaddr*>(const_cast<sockaddr_in*>(&destination));
        message.namelen = sizeof(destination);
        message.lpBuffers = &buffer;
        message.dwBufferCount = 1;
        message.Control.buf = control;
        message.Control.len = sizeof(control);
        WSACMSGHDR* header = WSA_CMSG_FIRSTHDR(&message);
        header->cmsg_level = IPPROTO_IP;
        header->cmsg_type = IP_PKTINFO;
        header->cmsg_len = WSA_CMSG_LEN(sizeof(in_pktinfo));
        auto* info = reinterpret_cast<in_pktinfo*>(WSA_CMSG_DATA(header));
        std::memset(info, 0, sizeof(*info));
        info->ipi_addr = source_address;
        message.Control.len = WSA_CMSG_SPACE(sizeof(in_pktinfo));
        DWORD sent = 0;
        if (send_message(socket, &message, 0, &sent, nullptr, nullptr) != 0 ||
            sent != payload.size()) {
            throw_socket_error("WSASendMsg", last_socket_error());
        }
#else
        iovec io{};
        io.iov_base = const_cast<std::uint8_t*>(payload.data());
        io.iov_len = payload.size();
        alignas(cmsghdr) char control[CMSG_SPACE(sizeof(in_pktinfo))];
        std::memset(control, 0, sizeof(control));
        msghdr message{};
        message.msg_name = const_cast<sockaddr_in*>(&destination);
        message.msg_namelen = sizeof(destination);
        message.msg_iov = &io;
        message.msg_iovlen = 1;
        message.msg_control = control;
        message.msg_controllen = sizeof(control);
        cmsghdr* header = CMSG_FIRSTHDR(&message);
        header->cmsg_level = IPPROTO_IP;
        header->cmsg_type = IP_PKTINFO;
        header->cmsg_len = CMSG_LEN(sizeof(in_pktinfo));
        auto* info = reinterpret_cast<in_pktinfo*>(CMSG_DATA(header));
        std::memset(info, 0, sizeof(*info));
        info->ipi_spec_dst = source_address;
        const auto sent = ::sendmsg(socket, &message, 0);
        if (sent < 0 || static_cast<std::size_t>(sent) != payload.size()) {
            throw_socket_error("sendmsg", last_socket_error());
        }
#endif
    }
};

UdpListener::UdpListener(const std::string& bind_address,
                           std::uint16_t port,
                           const std::string& source_address)
    : impl_(std::make_unique<Impl>()) {
    impl_->open(bind_address, port, source_address);
}

UdpListener::~UdpListener() = default;

std::optional<UdpDatagram> UdpListener::receive() {
    return impl_->receive(std::nullopt);
}

std::optional<UdpDatagram> UdpListener::receive_for(std::chrono::milliseconds timeout) {
    if (timeout < std::chrono::milliseconds::zero()) {
        throw std::invalid_argument("receive timeout cannot be negative");
    }
    return impl_->receive(timeout);
}

void UdpListener::send_to(const std::string& address,
                          std::uint16_t port,
                          const std::vector<std::uint8_t>& payload) {
    impl_->send_to(address, port, payload);
}

void UdpListener::shutdown() noexcept {
    impl_->stopped.store(true);
}

std::uint16_t UdpListener::port() const noexcept {
    return impl_->bound_port;
}

}  // namespace doip_uds
