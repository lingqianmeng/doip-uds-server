#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "doip_uds/ecu_identity.hpp"
#include "doip_uds/udp_transport.hpp"

namespace doip_uds {

inline constexpr std::uint16_t kStartupAnnouncementCount = 3;
inline constexpr auto kStartupAnnouncementMaxInitialDelay = std::chrono::milliseconds(500);
inline constexpr auto kStartupAnnouncementInterval = std::chrono::milliseconds(500);

/// Schedules the three ISO 13400-2 startup vehicle-identification announcements
/// without blocking the caller. Drive it from the UDP loop by bounding
/// receive_for() with time_until_next() and calling send_due().
class StartupVehicleAnnouncer {
public:
    using Clock = std::chrono::steady_clock;

    explicit StartupVehicleAnnouncer(
        const EcuIdentity& identity,
        std::uint16_t destination_port = kDoipUdpPort,
        Clock::time_point start_time = Clock::now(),
        std::optional<std::chrono::milliseconds> initial_delay = std::nullopt,
        std::chrono::milliseconds interval = kStartupAnnouncementInterval);

    /// True after all startup announcements have been attempted.
    bool done() const noexcept;

    /// Time until the next announcement is due, or nullopt once done().
    std::optional<std::chrono::milliseconds> time_until_next(
        Clock::time_point now = Clock::now()) const noexcept;

    /// Sends one announcement if it is due at `now` and schedules the next one.
    /// Each send is best effort: a failure is logged and does not throw.
    /// Returns true if an announcement attempt was made.
    bool send_due(UdpTransport& transport, Clock::time_point now = Clock::now());

    const std::string& destination_address() const noexcept;
    std::uint16_t destination_port() const noexcept;

private:
    std::vector<std::uint8_t> announcement_;
    std::string destination_address_;
    std::string vin_;
    std::uint16_t destination_port_;
    std::chrono::milliseconds interval_;
    std::uint16_t sent_count_{0};
    Clock::time_point next_send_time_;
};

/// Sends the three startup vehicle-identification announcements to
/// identity.broadcast_address on destination_port, using DoIP announcement
/// timing. The default destination is the IPv4 limited broadcast
/// 255.255.255.255 on port 13400. The announcement payload does not carry an IP
/// address; the source address of the UDP datagram is the server IP the tester
/// records.
/// Each send is best effort. A failure is logged and the remaining
/// announcements are still attempted after the normal interval. A failed send
/// does not throw.
/// If should_stop is provided and returns true, waiting is interrupted promptly
/// and any remaining announcements are skipped.
void send_startup_vehicle_announcements(
    UdpTransport& transport,
    const EcuIdentity& identity,
    std::uint16_t destination_port = kDoipUdpPort,
    const std::function<bool()>& should_stop = {});

/// Receives at most one datagram, handles a matching vehicle-identification
/// request, and sends its response to the datagram's sender.
/// Returns true if a datagram was received, including malformed requests.
/// A failed response send is logged and ignored, unless the error means the
/// UDP socket itself is unusable, in which case that exception propagates.
/// Receive failures also propagate.
bool process_next_vehicle_identification_request(
    UdpTransport& transport,
    const EcuIdentity& identity,
    std::chrono::milliseconds receive_timeout);

}  // namespace doip_uds
