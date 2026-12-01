# doip-uds-server

[![CI](https://github.com/lingqianmeng/doip-uds-server/actions/workflows/ci.yml/badge.svg)](https://github.com/lingqianmeng/doip-uds-server/actions/workflows/ci.yml)

A C++17 project for building a simulated ECU diagnostic server using DoIP (ISO 13400-2) and UDS (ISO 14229-1), with Raspberry Pi as a target platform.

> **Current status:** UDP discovery, TCP diagnostics, UDS services, and the Python tester are implemented. Docker deployment is verified on `amd64`, and CodeQL and Trivy scans are in place. Native Debian deployment and final release documentation remain open.

## Project layout

```text
apps/doip_server/       Executable entry point
config/                 ECU configuration example
include/doip_uds/       Public headers
src/                    Core library implementation
tests/unit/             GoogleTest unit tests
tests/integration/      Network integration tests
tools/                  Python and PowerShell demo clients
captures/               Local Wireshark captures (pcapng files are ignored)
CMakeLists.txt          Targets, compiler settings, and dependency setup
CMakePresets.json       Debug/release Ninja build presets
docs/                   Guides and demos, one folder per milestone (m2/ to m10/)
```

See the [project roadmap](docs/ROADMAP.md) for milestone progress and the
[documentation map](docs/ROADMAP_DOCUMENTATION_MAP.md) for guides, demos,
and their PR history.

## Build and test

Requirements: CMake 3.21 or newer, Ninja, Python 3.7 or newer, and a C++17-capable compiler. CMake selects the compiler available in the environment; the presets do not force GCC, MSVC, or a vcpkg triplet.

GoogleTest is used for C++ unit tests, Python's standard library drives the DoIP integration test, and `nlohmann/json` parses ECU configuration. CMake uses installed packages if available; otherwise it downloads the C++ dependencies with `FetchContent` during configuration. The fallback therefore requires network access on the first configure. **vcpkg is not used** by the current build.

From the repository root:

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

Use `release` instead of `debug` for a release build. Presets generate build files under `build/debug` and `build/release`.

Run the server from the repository root so it can find the default ECU configuration. It listens on all local IPv4 interfaces at UDP port 13400 and accepts TCP connections on TCP port 13400; press Ctrl+C to stop it.

```sh
# Linux
./build/debug/doip_server

# Windows PowerShell
.\build\debug\doip_server.exe

# Optional ECU configuration path
./build/debug/doip_server config/ecu_config.json
```

The server broadcasts three startup VAMs to `255.255.255.255:13400`, with a
random initial delay of up to 500 ms and 500 ms between announcements. To see
the broadcast on the network, start Wireshark on the active network adapter
before starting the server and use the display filter `udp.port == 13400`.
Each VAM is a DoIP payload type `0x0004`; the VIN is in the first 17 payload
bytes (UDP payload offsets 8–24). The server also prints a `[VAM startup]` log
line for each announcement. Sending an announcement is best effort. If the
host rejects the limited broadcast, the server logs
`[VAM startup] Warning: announcement 1/3 failed: ...` and still waits before
the remaining announcements. The process keeps serving TCP diagnostics and
UDP identification requests. A failed identification response is logged as
`[VAM response] Warning: ...` and does not stop the server unless the UDP
socket itself is unusable. Failure to bind a port, or to load the ECU
configuration, is still fatal.

```sh
# Discover on the local network (broadcast VIR, unicast VAM response)
python tools/doip_vir_vam_demo.py

# Or target loopback when both programs run on the same computer
python tools/doip_vir_vam_demo.py --destination 127.0.0.1
```

On Windows PowerShell, the same demo is available without Python:

```powershell
.\tools\doip_vir_vam_demo.ps1
.\tools\doip_vir_vam_demo.ps1 -Destination 127.0.0.1
```

For the complete Windows loopback-capture walkthrough using Scoop Wireshark,
see [demo_m3_5_udp_discovery](docs/m3/demo_m3_5_udp_discovery.md).

The demo prints the responding ECU's VIN, logical address, EID, and GID. The
server logs the reply as `[VAM response]`, distinct from startup announcements.
On the Wireshark capture, the VIR has payload type `0x0001`; its VAM response
has type `0x0004` and contains the same identity fields.
The server responds to UDP vehicle-identification requests and TCP routing
activation requests. After acknowledging a valid diagnostic message at the
DoIP transport layer, it dispatches UDS SessionControl (`0x10`), TesterPresent
(`0x3E`), simulated ECUReset (`0x11`), ReadDataByIdentifier (`0x22`), and
WriteDataByIdentifier (`0x2E`) requests.
ReadDTCInformation (`0x19`) supports status-masked count and record reports,
and ClearDiagnosticInformation (`0x14`) clears all configured synthetic DTCs
in extended session. SecurityAccess (`0x27`) demonstrates the poster-listed
Bootloader and AirbagDeployment seed/key pairs and gates writes to the sample
writable DID.

To see the TCP additions, the [M4.1 demo](docs/m4/demo_m4_1_tcp_connections.md)
shows TCP connections and concurrent clients alongside UDP discovery, while
[M4.2](docs/m4/demo_m4_2_tcp_message_framing.md) captures TCP traffic in Wireshark
and demonstrates split/coalesced writes and an oversized-length header.
The dedicated [M4.3 demo](docs/m4/demo_m4_3_routing_activation.md) checks routing
activation success and rejection responses over separate TCP connections. The
[M4.4 demo](docs/m4/demo_m4_4_diagnostic_message_transport.md) checks diagnostic
message ACK/NACK behavior after activation.
The [M4.5 demo](docs/m4/demo_m4_5_tcp_diagnostic_flow.md) captures startup VAMs
and a VIR/VAM discovery exchange alongside the connect → activation →
diagnostic-message ACK and UDS VIN-read exchange on one TCP connection.
The dedicated [M5 demo](docs/m5/demo_m5_uds_services.md) shows the separate DoIP
ACK and UDS responses for the three initial UDS services.
The [M6 DID services demo](docs/m6/demo_m6_did_services.md) reads the configured
VIN and simulated DID, then demonstrates extended-session DID writes.
The [M7 DTC services demo](docs/m7/demo_m7_dtc_services.md) reads synthetic DTC
counts and records, then clears the runtime DTC set.
The [M8 SecurityAccess demo](docs/m8/demo_m8_security_access.md) shows the
simulator seed/key sequence guarding a DID write.
The [M9 Python tester demo](docs/m9/demo_m9_python_tester.md) exercises the local
simulator through a standard-library DoIP client.
The [M10.3 Docker demo](docs/m10/demo_m10_3_docker.md) builds the image, publishes
TCP and UDP port 13400, and runs that tester against the container.

Without presets, a debug build can be configured explicitly:

```sh
cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug
ctest --test-dir build/debug --output-on-failure
```

## How the build is assembled

1. CMake reads `CMakeLists.txt` and configures a C++17 build with strict warnings.
2. It creates `doip_uds_core` from the implementation in `src/`, exposing headers under `include/`.
3. It creates `doip_server` from `apps/doip_server/main.cpp`, linked to the core library.
4. With `DOIP_BUILD_TESTS=ON` (the default), it finds or downloads GoogleTest, creates the C++ unit/integration test targets, and registers them with CTest, plus the Python DoIP tester integration test and, on Unix-like systems, a `SIGTERM` shutdown test.
5. Ninja executes the generated compile and link steps. CTest runs the registered tests.

The core library exposes DoIP and vehicle-identification codecs, UDP/TCP
transport, routing activation, diagnostic-message policy, and a
transport-independent UDS dispatcher with per-connection session state. The
executable handles UDP discovery and TCP routing activation, sends DoIP
Diagnostic Message ACK/NACK frames, then dispatches the M5–M8 UDS services
and sends any UDS response in a reverse-addressed Diagnostic Message. ECUReset
is simulated and does not restart the process. M3.1 and M3.2
standards-specific checks are based on the project's local reference copy of
ISO 13400-2:2012(E).
M4.3 and M4.4 implement version-0x02 message formats and selected address
policies; they do not claim complete conformance to this or later editions.
See [`docs/m2/m2_doip_header_codec.md`](docs/m2/m2_doip_header_codec.md),
[`docs/m3/m3_1_vehicle_identification_codec.md`](docs/m3/m3_1_vehicle_identification_codec.md),
[`docs/m3/m3_2_ecu_identity_configuration.md`](docs/m3/m3_2_ecu_identity_configuration.md),
[`docs/m3/m3_3_udp_transport.md`](docs/m3/m3_3_udp_transport.md),
[`docs/m3/m3_4_vehicle_identification_handler.md`](docs/m3/m3_4_vehicle_identification_handler.md),
[`docs/m4/m4_1_tcp_transport.md`](docs/m4/m4_1_tcp_transport.md),
[`docs/m4/m4_2_tcp_message_framing.md`](docs/m4/m4_2_tcp_message_framing.md),
[`docs/m4/m4_3_routing_activation.md`](docs/m4/m4_3_routing_activation.md),
[`docs/m4/m4_4_diagnostic_message_transport.md`](docs/m4/m4_4_diagnostic_message_transport.md),
[`docs/m4/m4_5_tcp_diagnostic_flow.md`](docs/m4/m4_5_tcp_diagnostic_flow.md),
[`docs/m5/m5_uds_dispatcher.md`](docs/m5/m5_uds_dispatcher.md),
[`docs/m6/m6_did_services.md`](docs/m6/m6_did_services.md),
[`docs/m7/m7_dtc_services.md`](docs/m7/m7_dtc_services.md), and
[`docs/m8/m8_security_access.md`](docs/m8/m8_security_access.md)
for implementation details.
