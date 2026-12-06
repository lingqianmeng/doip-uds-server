#include "doip_uds/vehicle_identification_server.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <random>
#include <string>
#include <system_error>
#include <thread>

#include "doip_uds/vehicle_identification_handler.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#endif

namespace doip_uds {
namespace {

constexpr char kIpv4LimitedBroadcastAddress[] = "255.255.255.255";
constexpr auto kStopPollInterval = std::chrono::milliseconds(20);

std::chrono::milliseconds initial_announcement_delay() {
    std::random_device random_device;
    std::mt19937 generator(random_device());
    std::uniform_int_distribution<int> delay_ms(
        0, static_cast<int>(kStartupAnnouncementMaxInitialDelay.count()));
    return std::chrono::milliseconds(delay_ms(generator));
}

std::string vin_string(const EcuIdentity& identity) {
    return {identity.vin.begin(), identity.vin.end()};
}

bool error_is(const std::error_code& code, std::errc condition) {
    return code == std::make_error_condition(condition);
}

// Permission and reachability failures are specific to one destination. The
// listening socket can still receive and can still answer other peers.
// Examples: EPERM, EACCES, ENETUNREACH, EHOSTUNREACH, ECONNREFUSED, EMSGSIZE,
// ENOBUFS, and EAGAIN. Only errors that mean this socket can no longer send
// are fatal.
bool udp_send_failure_is_fatal(const std::system_error& error) {
    const std::error_code code = error.code();
    if (error_is(code, std::errc::bad_file_descriptor) ||
        error_is(code, std::errc::not_a_socket) ||
        error_is(code, std::errc::bad_address) ||
        error_is(code, std::errc::broken_pipe)) {
        return true;
    }
#ifdef _WIN32
    if (code.category() == std::system_category()) {
        switch (code.value()) {
        case WSAEBADF:
        case WSAENOTSOCK:
        case WSAEFAULT:
        case WSAESHUTDOWN:
            return true;
        default:
            break;
        }
    }
#endif
    return false;
}

}  // namespace

StartupVehicleAnnouncer::StartupVehicleAnnouncer(
    const EcuIdentity& identity,
    std::uint16_t destination_port,
    Clock::time_point start_time,
    std::optional<std::chrono::milliseconds> initial_delay,
    std::chrono::milliseconds interval)
    : announcement_(make_vehicle_identification_response_datagram(identity)),
      destination_address_(identity.broadcast_address.empty()
                               ? std::string(kIpv4LimitedBroadcastAddress)
                               : identity.broadcast_address),
      vin_(vin_string(identity)),
      destination_port_(destination_port),
      interval_(std::max(std::chrono::milliseconds::zero(), interval)),
      next_send_time_(
          start_time +
          std::max(std::chrono::milliseconds::zero(),
                   initial_delay ? *initial_delay : initial_announcement_delay())) {}

bool StartupVehicleAnnouncer::done() const noexcept {
    return sent_count_ >= kStartupAnnouncementCount;
}

std::optional<std::chrono::milliseconds> StartupVehicleAnnouncer::time_until_next(
    Clock::time_point now) const noexcept {
    if (done()) {
        return std::nullopt;
    }
    if (now >= next_send_time_) {
        return std::chrono::milliseconds::zero();
    }
    return std::chrono::ceil<std::chrono::milliseconds>(next_send_time_ - now);
}

bool StartupVehicleAnnouncer::send_due(UdpTransport& transport, Clock::time_point now) {
    if (done() || now < next_send_time_) {
        return false;
    }

    const auto attempt = static_cast<std::uint16_t>(sent_count_ + 1);
    try {
        transport.send_to(destination_address_, destination_port_, announcement_);
        std::cout << "[VAM startup] Sent " << attempt << '/' << kStartupAnnouncementCount
                  << " to " << destination_address_ << ':' << destination_port_
                  << " VIN=" << vin_ << std::endl;
    } catch (const std::exception& error) {
        std::cout << "[VAM startup] Warning: announcement " << attempt << '/'
                  << kStartupAnnouncementCount << " failed: " << error.what() << std::endl;
    }

    ++sent_count_;
    // Keep the ISO 13400-2 spacing even when this announcement could not be sent.
    if (!done()) {
        next_send_time_ = now + interval_;
    }
    return true;
}

const std::string& StartupVehicleAnnouncer::destination_address() const noexcept {
    return destination_address_;
}

std::uint16_t StartupVehicleAnnouncer::destination_port() const noexcept {
    return destination_port_;
}

void send_startup_vehicle_announcements(UdpTransport& transport,
                                        const EcuIdentity& identity,
                                        std::uint16_t destination_port,
                                        const std::function<bool()>& should_stop) {
    StartupVehicleAnnouncer announcer(identity, destination_port);

    while (!announcer.done()) {
        if (should_stop && should_stop()) {
            return;
        }
        const auto now = StartupVehicleAnnouncer::Clock::now();
        if (announcer.send_due(transport, now)) {
            continue;
        }
        const auto until_next = announcer.time_until_next(now);
        if (!until_next) {
            break;
        }
        const auto sleep_duration =
            should_stop ? std::min(*until_next, kStopPollInterval) : *until_next;
        std::this_thread::sleep_for(sleep_duration);
    }
}

bool process_next_vehicle_identification_request(
    UdpTransport& transport,
    const EcuIdentity& identity,
    std::chrono::milliseconds receive_timeout) {
    const auto datagram = transport.receive_for(receive_timeout);
    if (!datagram) {
        return false;
    }

    const auto response =
        handle_vehicle_identification_datagram(identity, datagram->payload);
    if (!response) {
        return true;
    }

    try {
        transport.send_to(datagram->sender_address, datagram->sender_port, *response);
    } catch (const std::system_error& error) {
        if (udp_send_failure_is_fatal(error)) {
            throw;
        }
        std::cout << "[VAM response] Warning: response to " << datagram->sender_address
                  << ':' << datagram->sender_port << " failed: " << error.what() << std::endl;
        return true;
    }

    std::cout << "[VAM response] Sent to " << datagram->sender_address << ':'
              << datagram->sender_port << " VIN=" << vin_string(identity) << std::endl;
    return true;
}

}  // namespace doip_uds
