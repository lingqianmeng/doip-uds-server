#include "doip_uds/tcp_transport.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <stdexcept>
#include <system_error>
#include <utility>

#include "doip_uds/doip_header.hpp"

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
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
using SocketHandle = int;
constexpr SocketHandle kInvalidSocket = -1;
#endif

namespace doip_uds {
namespace {

constexpr auto kAcceptPollInterval = std::chrono::milliseconds(100);
constexpr auto kSendTimeout = std::chrono::seconds(3);
constexpr std::size_t kTcpReadBufferSize = 4096;

#ifdef _WIN32
using PollDescriptor = WSAPOLLFD;
#else
using PollDescriptor = pollfd;
#endif

int poll_descriptors(PollDescriptor* descriptors,
                     std::size_t count,
                     std::chrono::milliseconds timeout) {
    const auto timeout_ms = static_cast<int>(timeout.count());
#ifdef _WIN32
    return WSAPoll(descriptors, static_cast<ULONG>(count), timeout_ms);
#else
    return ::poll(descriptors, static_cast<nfds_t>(count), timeout_ms);
#endif
}

PollDescriptor make_read_descriptor(SocketHandle socket) {
    PollDescriptor descriptor{};
    descriptor.fd = socket;
    descriptor.events = POLLIN;
    return descriptor;
}

int poll_readable(SocketHandle socket, std::chrono::milliseconds timeout) {
    auto descriptor = make_read_descriptor(socket);
    return poll_descriptors(&descriptor, 1, timeout);
}

int last_socket_error() noexcept {
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}

[[noreturn]] void throw_socket_error(const char* operation, int error) {
    throw std::system_error(error, std::system_category(), operation);
}

void set_send_timeout(SocketHandle socket) {
    const auto milliseconds =
        std::chrono::duration_cast<std::chrono::milliseconds>(kSendTimeout).count();
#ifdef _WIN32
    const DWORD timeout = static_cast<DWORD>(milliseconds);
#else
    timeval timeout{};
    timeout.tv_sec = static_cast<time_t>(milliseconds / 1000);
    timeout.tv_usec = static_cast<suseconds_t>((milliseconds % 1000) * 1000);
#endif
    if (setsockopt(socket,
                   SOL_SOCKET,
                   SO_SNDTIMEO,
                   reinterpret_cast<const char*>(&timeout),
                   sizeof(timeout)) != 0) {
        throw_socket_error("setsockopt(SO_SNDTIMEO)", last_socket_error());
    }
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

struct TcpConnection::Impl {
    SocketHandle socket{kInvalidSocket};
    std::string remote_address;
    std::uint16_t remote_port{};
    std::vector<std::uint8_t> receive_buffer;
    bool peer_closed{false};
#ifdef _WIN32
    bool winsock_started{false};
#endif

    ~Impl() {
        close_socket(socket);
#ifdef _WIN32
        if (winsock_started) {
            WSACleanup();
        }
#endif
    }

    void initialize_winsock() {
#ifdef _WIN32
        WSADATA data{};
        const int startup_result = WSAStartup(MAKEWORD(2, 2), &data);
        if (startup_result != 0) {
            throw_socket_error("WSAStartup", startup_result);
        }
        winsock_started = true;
#endif
    }
};

struct TcpListener::Impl {
    SocketHandle socket{kInvalidSocket};
    std::uint16_t bound_port{};
    std::atomic<bool> stopped{false};
#ifdef _WIN32
    bool winsock_started{false};
#endif

    ~Impl() {
        close_socket(socket);
#ifdef _WIN32
        if (winsock_started) {
            WSACleanup();
        }
#endif
    }

    void open(const std::string& bind_address, std::uint16_t requested_port) {
#ifdef _WIN32
        WSADATA data{};
        const int startup_result = WSAStartup(MAKEWORD(2, 2), &data);
        if (startup_result != 0) {
            throw_socket_error("WSAStartup", startup_result);
        }
        winsock_started = true;
#endif

        socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (socket == kInvalidSocket) {
            throw_socket_error("socket", last_socket_error());
        }

        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(requested_port);
        if (inet_pton(AF_INET, bind_address.c_str(), &address.sin_addr) != 1) {
            throw std::invalid_argument("bind address must be a valid IPv4 address");
        }

#ifndef _WIN32
        // Allow restarting while old connections are in TIME_WAIT.
        const int reuse_address = 1;
        if (setsockopt(socket, SOL_SOCKET, SO_REUSEADDR, &reuse_address,
                       sizeof(reuse_address)) != 0) {
            throw_socket_error("setsockopt(SO_REUSEADDR)", last_socket_error());
        }
#endif

        if (::bind(socket, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0) {
            throw_socket_error("bind", last_socket_error());
        }
        if (::listen(socket, SOMAXCONN) != 0) {
            throw_socket_error("listen", last_socket_error());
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

    std::optional<TcpConnection> accept_for(std::chrono::milliseconds timeout) {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (!stopped.load()) {
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                deadline - std::chrono::steady_clock::now());
            const auto wait_duration =
                std::max(std::chrono::milliseconds::zero(),
                         std::min(kAcceptPollInterval, remaining));

            const int ready = poll_readable(socket, wait_duration);
            if (ready == 0) {
                if (std::chrono::steady_clock::now() >= deadline) {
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
                throw_socket_error("poll", last_socket_error());
            }
            if (stopped.load()) {
                return std::nullopt;
            }

            sockaddr_in peer{};
#ifdef _WIN32
            int peer_size = sizeof(peer);
#else
            socklen_t peer_size = sizeof(peer);
#endif
            const SocketHandle client =
                ::accept(socket, reinterpret_cast<sockaddr*>(&peer), &peer_size);
            if (client == kInvalidSocket) {
                const int error = last_socket_error();
#ifdef _WIN32
                if (error == WSAEWOULDBLOCK) {
                    continue;
                }
#else
                if (error == EINTR) {
                    continue;
                }
                if (error == EAGAIN || error == EWOULDBLOCK) {
                    continue;
                }
#endif
                if (stopped.load()) {
                    return std::nullopt;
                }
                throw_socket_error("accept", error);
            }

            auto connection = std::make_unique<TcpConnection::Impl>();
            connection->socket = client;
            connection->initialize_winsock();
            set_send_timeout(client);
            char peer_address[INET_ADDRSTRLEN]{};
            if (inet_ntop(AF_INET, &peer.sin_addr, peer_address, sizeof(peer_address)) == nullptr) {
                throw_socket_error("inet_ntop", last_socket_error());
            }
            connection->remote_address = peer_address;
            connection->remote_port = ntohs(peer.sin_port);
            return TcpConnection(std::move(connection));
        }
        return std::nullopt;
    }
};

TcpConnection::TcpConnection(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}

TcpConnection::~TcpConnection() = default;

TcpConnection::TcpConnection(TcpConnection&&) noexcept = default;

TcpConnection& TcpConnection::operator=(TcpConnection&&) noexcept = default;

bool TcpConnection::is_connected() const {
    if (!impl_ || impl_->socket == kInvalidSocket) {
        return false;
    }
    if (!impl_->receive_buffer.empty()) {
        return true;
    }

    const int ready = poll_readable(impl_->socket, std::chrono::milliseconds::zero());
    if (ready == 0) {
        return true;
    }
    if (ready < 0) {
#ifndef _WIN32
        if (errno == EINTR) {
            return true;
        }
#endif
        throw_socket_error("poll", last_socket_error());
    }

    char byte{};
#ifdef _WIN32
    const int received = recv(impl_->socket, &byte, 1, MSG_PEEK);
#else
    const auto received = recv(impl_->socket, &byte, 1, MSG_PEEK | MSG_DONTWAIT);
#endif
    if (received > 0) {
        return true;
    }
    if (received == 0) {
        return false;
    }

    const int error = last_socket_error();
#ifdef _WIN32
    if (error == WSAEWOULDBLOCK) {
        return true;
    }
    if (error == WSAECONNRESET || error == WSAENOTCONN || error == WSAESHUTDOWN) {
        return false;
    }
#else
    if (error == EAGAIN || error == EWOULDBLOCK || error == EINTR) {
        return true;
    }
    if (error == ECONNRESET || error == ENOTCONN) {
        return false;
    }
#endif
    throw_socket_error("recv(MSG_PEEK)", error);
}

std::optional<std::vector<std::uint8_t>> TcpConnection::receive_message_for(
    std::chrono::milliseconds timeout) {
    if (timeout < std::chrono::milliseconds::zero()) {
        throw std::invalid_argument("receive timeout cannot be negative");
    }
    if (!impl_ || impl_->socket == kInvalidSocket) {
        return std::nullopt;
    }

    const auto deadline = std::chrono::steady_clock::now() + timeout;
    std::array<char, kTcpReadBufferSize> incoming{};
    while (true) {
        if (impl_->receive_buffer.size() >= kDoipGenericHeaderSize) {
            const auto header =
                decode_doip_header(impl_->receive_buffer.data(), impl_->receive_buffer.size());
            if (!header) {
                throw std::runtime_error("invalid DoIP generic header");
            }
            if (header->payload_length > kMaxDoipTcpPayloadSize) {
                throw std::length_error("DoIP TCP payload exceeds the configured maximum");
            }

            const auto message_size =
                kDoipGenericHeaderSize + static_cast<std::size_t>(header->payload_length);
            if (impl_->receive_buffer.size() >= message_size) {
                const auto message_end =
                    impl_->receive_buffer.begin() +
                    static_cast<std::vector<std::uint8_t>::difference_type>(message_size);
                std::vector<std::uint8_t> message(impl_->receive_buffer.begin(), message_end);
                impl_->receive_buffer.erase(impl_->receive_buffer.begin(), message_end);
                return message;
            }
        }

        if (impl_->peer_closed) {
            if (impl_->receive_buffer.empty()) {
                return std::nullopt;
            }
            throw std::runtime_error("TCP peer closed before a complete DoIP message was received");
        }

        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now());
        const auto wait_duration =
            std::max(std::chrono::milliseconds::zero(),
                     std::min(kAcceptPollInterval, remaining));

        const int ready = poll_readable(impl_->socket, wait_duration);
        if (ready == 0) {
            if (std::chrono::steady_clock::now() >= deadline) {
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
            throw_socket_error("poll", last_socket_error());
        }

#ifdef _WIN32
        const int received = recv(impl_->socket,
                                  incoming.data(),
                                  static_cast<int>(incoming.size()),
                                  0);
#else
        const auto received =
            recv(impl_->socket, incoming.data(), incoming.size(), 0);
#endif
        if (received > 0) {
            const auto* bytes = reinterpret_cast<const std::uint8_t*>(incoming.data());
            impl_->receive_buffer.insert(
                impl_->receive_buffer.end(), bytes, bytes + static_cast<std::size_t>(received));
            continue;
        }
        if (received == 0) {
            impl_->peer_closed = true;
            continue;
        }

        const int error = last_socket_error();
#ifdef _WIN32
        if (error == WSAEWOULDBLOCK) {
            if (std::chrono::steady_clock::now() >= deadline) {
                return std::nullopt;
            }
            continue;
        }
#else
        if (error == EINTR) {
            continue;
        }
        if (error == EAGAIN || error == EWOULDBLOCK) {
            if (std::chrono::steady_clock::now() >= deadline) {
                return std::nullopt;
            }
            continue;
        }
#endif
        throw_socket_error("recv", error);
    }
}

void TcpConnection::send_message(std::uint16_t payload_type,
                                 const std::vector<std::uint8_t>& payload) {
    if (payload.size() > kMaxDoipTcpPayloadSize) {
        throw std::length_error("DoIP TCP payload exceeds the configured maximum");
    }
    if (!impl_ || impl_->socket == kInvalidSocket) {
        throw std::logic_error("cannot send on an invalid TCP connection");
    }

    const auto header = encode_doip_header(
        {kDoipProtocolVersion, payload_type, static_cast<std::uint32_t>(payload.size())});
    std::vector<std::uint8_t> message;
    message.reserve(header.size() + payload.size());
    message.insert(message.end(), header.begin(), header.end());
    message.insert(message.end(), payload.begin(), payload.end());

    std::size_t offset = 0;
    const auto send_deadline = std::chrono::steady_clock::now() + kSendTimeout;
    while (offset < message.size()) {
        if (std::chrono::steady_clock::now() >= send_deadline) {
            throw_socket_error("send",
#ifdef _WIN32
                               WSAETIMEDOUT
#else
                               ETIMEDOUT
#endif
            );
        }
#ifdef _WIN32
        const int sent = send(impl_->socket,
                              reinterpret_cast<const char*>(message.data() + offset),
                              static_cast<int>(message.size() - offset),
                              0);
#else
        int flags = 0;
#ifdef MSG_NOSIGNAL
        flags = MSG_NOSIGNAL;
#endif
        const auto sent = send(impl_->socket,
                               message.data() + offset,
                               message.size() - offset,
                               flags);
#endif
        if (sent > 0) {
            offset += static_cast<std::size_t>(sent);
            continue;
        }
        if (sent == 0) {
            throw std::runtime_error("TCP connection closed while sending a DoIP message");
        }

        const int error = last_socket_error();
#ifdef _WIN32
        if (error == WSAEINTR) {
            continue;
        }
#else
        if (error == EINTR) {
            continue;
        }
#endif
        throw_socket_error("send", error);
    }
}

const std::string& TcpConnection::peer_address() const noexcept {
    static const std::string empty;
    return impl_ ? impl_->remote_address : empty;
}

std::uint16_t TcpConnection::peer_port() const noexcept {
    return impl_ ? impl_->remote_port : 0;
}

TcpListener::TcpListener(const std::string& bind_address, std::uint16_t port)
    : impl_(std::make_unique<Impl>()) {
    impl_->open(bind_address, port);
}

TcpListener::~TcpListener() = default;

std::optional<TcpConnection> TcpListener::accept_for(std::chrono::milliseconds timeout) {
    if (timeout < std::chrono::milliseconds::zero()) {
        throw std::invalid_argument("accept timeout cannot be negative");
    }
    return impl_->accept_for(timeout);
}

bool TcpListener::wait_for_activity(const std::vector<const TcpConnection*>& connections,
                                    std::chrono::milliseconds timeout) {
    if (timeout < std::chrono::milliseconds::zero()) {
        throw std::invalid_argument("activity timeout cannot be negative");
    }
    if (impl_->stopped.load()) {
        return true;
    }

    const auto has_complete_buffered_message = [](const auto& state) {
        if (state.peer_closed && !state.receive_buffer.empty()) {
            return true;  // Let receive_message_for report incomplete-message close.
        }
        if (state.receive_buffer.size() < kDoipGenericHeaderSize) {
            return false;
        }
        const auto header =
            decode_doip_header(state.receive_buffer.data(), state.receive_buffer.size());
        if (!header || header->payload_length > kMaxDoipTcpPayloadSize) {
            return true;  // Let receive_message_for report the invalid or oversized header.
        }
        return state.receive_buffer.size() >=
               kDoipGenericHeaderSize + static_cast<std::size_t>(header->payload_length);
    };

    std::vector<PollDescriptor> descriptors;
    descriptors.reserve(connections.size() + 1);
    descriptors.push_back(make_read_descriptor(impl_->socket));
    for (const auto* connection : connections) {
        if (!connection || !connection->impl_ || connection->impl_->socket == kInvalidSocket) {
            continue;
        }
        if (has_complete_buffered_message(*connection->impl_)) {
            return true;
        }
        descriptors.push_back(make_read_descriptor(connection->impl_->socket));
    }

    const int ready = poll_descriptors(
        descriptors.data(), descriptors.size(), std::min(timeout, kAcceptPollInterval));
    if (ready < 0) {
#ifndef _WIN32
        if (errno == EINTR) {
            return false;
        }
#endif
        throw_socket_error("poll", last_socket_error());
    }
    return ready > 0;
}

void TcpListener::shutdown() noexcept {
    impl_->stopped.store(true);
}

std::uint16_t TcpListener::port() const noexcept {
    return impl_->bound_port;
}

}  // namespace doip_uds
