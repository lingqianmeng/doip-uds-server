#include "doip_uds/udp_transport.hpp"

#include <chrono>
#include <cstdint>
#include <stdexcept>
#include <system_error>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using TestSocket = SOCKET;
constexpr TestSocket kInvalidTestSocket = INVALID_SOCKET;
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using TestSocket = int;
constexpr TestSocket kInvalidTestSocket = -1;
#endif

namespace {

void close_test_socket(TestSocket socket) {
#ifdef _WIN32
    closesocket(socket);
#else
    close(socket);
#endif
}

struct SentDatagram {
    std::uint16_t sender_port;
    TestSocket socket;

    SentDatagram(std::uint16_t source_port, TestSocket source_socket)
        : sender_port(source_port), socket(source_socket) {}

    ~SentDatagram() {
        close_test_socket(socket);
    }

    SentDatagram(const SentDatagram&) = delete;
    SentDatagram& operator=(const SentDatagram&) = delete;
};

SentDatagram send_to_loopback(std::uint16_t port, const std::vector<std::uint8_t>& payload) {
    const TestSocket socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (socket == kInvalidTestSocket) {
        throw std::runtime_error("Failed to create UDP test socket");
    }

    sockaddr_in destination{};
    destination.sin_family = AF_INET;
    destination.sin_port = htons(port);
    if (inet_pton(AF_INET, "127.0.0.1", &destination.sin_addr) != 1) {
        close_test_socket(socket);
        throw std::runtime_error("Failed to parse loopback address");
    }

#ifdef _WIN32
    const int sent = sendto(socket,
                            reinterpret_cast<const char*>(payload.data()),
                            static_cast<int>(payload.size()),
                            0,
                            reinterpret_cast<const sockaddr*>(&destination),
                            sizeof(destination));
#else
    const auto sent = sendto(socket,
                             payload.data(),
                             payload.size(),
                             0,
                             reinterpret_cast<const sockaddr*>(&destination),
                             sizeof(destination));
#endif
    if (sent < 0 || static_cast<std::size_t>(sent) != payload.size()) {
        close_test_socket(socket);
        throw std::runtime_error("Failed to send UDP test datagram");
    }

    sockaddr_in local_address{};
#ifdef _WIN32
    int local_address_size = sizeof(local_address);
#else
    socklen_t local_address_size = sizeof(local_address);
#endif
    if (getsockname(socket, reinterpret_cast<sockaddr*>(&local_address), &local_address_size) != 0) {
        close_test_socket(socket);
        throw std::runtime_error("Failed to read UDP test sender port");
    }
    const auto sender_port = ntohs(local_address.sin_port);
    return SentDatagram{sender_port, socket};
}

}  // namespace

TEST(UdpListener, BindsEphemeralPortAndReceivesDatagramWithSender) {
    doip_uds::UdpListener listener("127.0.0.1", 0);
    ASSERT_NE(listener.port(), 0);

    const std::vector<std::uint8_t> expected_payload{0x02, 0xFD, 0x00, 0x01};
    const auto sent = send_to_loopback(listener.port(), expected_payload);
    const auto received = listener.receive();

    ASSERT_TRUE(received.has_value());
    EXPECT_EQ(received->payload, expected_payload);
    EXPECT_EQ(received->sender_address, "127.0.0.1");
    EXPECT_EQ(received->sender_port, sent.sender_port);
}

TEST(UdpListener, ReportsAddressAlreadyInUse) {
    doip_uds::UdpListener first("127.0.0.1", 0);

    try {
        doip_uds::UdpListener second("127.0.0.1", first.port());
        FAIL() << "Expected binding an occupied UDP port to fail";
    } catch (const std::system_error& error) {
        EXPECT_NE(std::string(error.what()).find("bind"), std::string::npos);
    }
}

TEST(UdpListener, RejectsInvalidBindAddress) {
    EXPECT_THROW(doip_uds::UdpListener("not-an-ip-address", 0), std::invalid_argument);
}

TEST(UdpListener, ShutdownInterruptsWaitingReceive) {
    doip_uds::UdpListener listener("127.0.0.1", 0);
    std::optional<doip_uds::UdpDatagram> received;
    std::thread receiver([&listener, &received] {
        received = listener.receive();
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    listener.shutdown();
    receiver.join();

    EXPECT_FALSE(received.has_value());
    EXPECT_FALSE(listener.receive().has_value());
}

TEST(UdpListener, ReceiveForReturnsNulloptAfterTimeout) {
    doip_uds::UdpListener listener("127.0.0.1", 0);

    EXPECT_FALSE(listener.receive_for(std::chrono::milliseconds(20)).has_value());
}

TEST(UdpListener, SendToRejectsInvalidDestinationAddress) {
    doip_uds::UdpListener listener("127.0.0.1", 0);

    EXPECT_THROW(listener.send_to("not-an-ip-address", 13400, {}), std::invalid_argument);
}

TEST(UdpListener, SendUsesConfiguredSourceAddress) {
    const TestSocket receiver = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    ASSERT_NE(receiver, kInvalidTestSocket);
    sockaddr_in receive_address{};
    receive_address.sin_family = AF_INET;
    receive_address.sin_port = htons(0);
    ASSERT_EQ(inet_pton(AF_INET, "127.0.0.1", &receive_address.sin_addr), 1);
    ASSERT_EQ(::bind(receiver, reinterpret_cast<sockaddr*>(&receive_address), sizeof(receive_address)),
              0);
#ifdef _WIN32
    int address_size = sizeof(receive_address);
#else
    socklen_t address_size = sizeof(receive_address);
#endif
    ASSERT_EQ(getsockname(receiver, reinterpret_cast<sockaddr*>(&receive_address), &address_size), 0);

    doip_uds::UdpListener sender("0.0.0.0", 0, "127.0.0.1");
    ASSERT_NO_THROW(sender.send_to("127.0.0.1", ntohs(receive_address.sin_port), {0x11, 0x22}));

    std::uint8_t payload[8]{};
    sockaddr_in sender_address{};
#ifdef _WIN32
    int sender_size = sizeof(sender_address);
#else
    socklen_t sender_size = sizeof(sender_address);
#endif
#ifdef _WIN32
    const int received = recvfrom(receiver,
                                  reinterpret_cast<char*>(payload),
                                  sizeof(payload),
                                  0,
                                  reinterpret_cast<sockaddr*>(&sender_address),
                                  &sender_size);
#else
    const auto received = recvfrom(receiver,
                                   payload,
                                   sizeof(payload),
                                   0,
                                   reinterpret_cast<sockaddr*>(&sender_address),
                                   &sender_size);
#endif
    close_test_socket(receiver);
    ASSERT_EQ(received, 2);
    char source[INET_ADDRSTRLEN]{};
    ASSERT_NE(inet_ntop(AF_INET, &sender_address.sin_addr, source, sizeof(source)), nullptr);
    EXPECT_EQ(std::string(source), "127.0.0.1");
    EXPECT_EQ(payload[0], 0x11);
    EXPECT_EQ(payload[1], 0x22);
}

TEST(UdpListener, SendsLimitedBroadcastDatagram) {
    doip_uds::UdpListener listener("0.0.0.0", 0);

    EXPECT_NO_THROW(listener.send_to("255.255.255.255", doip_uds::kDoipUdpPort, {0x01}));
}

TEST(UdpListener, SendToRejectsOversizedDatagram) {
    doip_uds::UdpListener listener("127.0.0.1", 0);
    const std::vector<std::uint8_t> payload(65508);

    EXPECT_THROW(listener.send_to("127.0.0.1", 13400, payload), std::invalid_argument);
}
