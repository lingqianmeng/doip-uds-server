# ROADMAP

This checklist tracks project progress and what remains. For milestone
guides, demos, and the PRs behind them, see the
[roadmap documentation map](ROADMAP_DOCUMENTATION_MAP.md).

- [x] M1 Project setup, CI
- [x] M2 DoIP header codec
- [x] M3 UDP vehicle identification
  - [x] **M3.1 — Payload codec:** represent broadcast, VIN-targeted, and EID-targeted identification requests and the identification response; encode/decode their payload bytes. **Done when:** field order, byte order, payload types, and exact sizes are covered by unit tests.
  - [x] **M3.2 — ECU identity configuration:** load the ECU's VIN, logical address, EID, and GID from `config/ecu_config.json`. **Done when:** valid configuration produces a typed identity and invalid/missing fields produce a clear startup error; validation has unit tests.
  - [x] **M3.3 — UDP transport:** create a cross-platform UDP listener on the DoIP port (13400), separate from protocol handling. **Done when:** it can bind, receive datagrams, report bind/receive errors, and shut down cleanly; transport behavior has tests where practical.
  - [x] **M3.4 — Request handling:** connect datagrams, generic-header parsing, M3.1 payload decoding, and the configured identity. **Done when:** valid broadcast and matching VIN/EID requests produce a correctly framed vehicle-identification response, while malformed or non-matching requests do not produce a response.
  - [x] **M3.5 — Integration and usage:** demonstrate startup vehicle announcements and client discovery. **Done when:** an automated integration test verifies UDP request/response; startup sends three broadcast VAMs; and the README and [demo_m3_5_udp_discovery](m3/demo_m3_5_udp_discovery.md) cover startup, packet capture, and the VIR/VAM demo client.
- [x] M4 TCP routing activation and diagnostic messages
  - [x] **M4.1 — TCP transport:** add a cross-platform TCP listener on DoIP port 13400 and manage accepted connections. **Done when:** connection lifecycle and shutdown are tested, and the supported client/session policy is documented. See the [m4_1_tcp_transport](m4/m4_1_tcp_transport.md) and [demo_m4_1_tcp_connections](m4/demo_m4_1_tcp_connections.md).
  - [x] **M4.2 — TCP message framing:** assemble complete DoIP messages from the TCP byte stream using the generic header. **Done when:** fragmented headers/payloads, multiple messages in one read, and invalid or oversized lengths are handled and tested. See the [m4_2_tcp_message_framing](m4/m4_2_tcp_message_framing.md) and [demo_m4_2_tcp_message_framing](m4/demo_m4_2_tcp_message_framing.md).
  - [x] **M4.3 — Routing activation:** encode/decode Routing Activation Request (`0x0005`) and Response (`0x0006`), apply the selected Default-activation and test-equipment-address policies, and track activation per connection. The server rejects unsupported activation types and duplicate active addresses. See the [m4_3_routing_activation](m4/m4_3_routing_activation.md).
  - [x] **M4.4 — Diagnostic-message transport:** accept Diagnostic Messages (`0x8001`) only after activation, require the source to match the active tester and the target to match the configured ECU, and send ACK (`0x8002`) or NACK (`0x8003`) responses. M4.4 preserves accepted UDS bytes for the dispatcher added in M5. See the [m4_4_diagnostic_message_transport](m4/m4_4_diagnostic_message_transport.md) and [demo_m4_4_diagnostic_message_transport](m4/demo_m4_4_diagnostic_message_transport.md).
  - [x] **M4.5 — Integration and usage:** verify TCP connect → routing activation → diagnostic-message flow on one connection and document the live exchange. The integration test checks the routing response, diagnostic ACK, and preserved UDS bytes. See the [m4_5_tcp_diagnostic_flow](m4/m4_5_tcp_diagnostic_flow.md) and [demo_m4_5_tcp_diagnostic_flow](m4/demo_m4_5_tcp_diagnostic_flow.md).
- [x] M5 UDS dispatcher, 0x10 / 0x3E / 0x11
  - [x] **M5.1 — Define the UDS boundary:** agreed on the dispatcher interface, per-connection UDS state, the DoIP ACK versus UDS response flow, supported subfunctions, timing values, and negative-response behavior. See the [M5 UDS boundary](m5/m5_uds_dispatcher.md).
  - [x] **M5.2 — Build the UDS services:** implemented SessionControl (`0x10`), TesterPresent (`0x3E`), and simulated ECUReset (`0x11`); integrated the dispatcher with TCP diagnostics; added unit and integration tests; and provided one M5 guide and one dedicated M5 demo. See the [M5 UDS dispatcher guide](m5/m5_uds_dispatcher.md) and [M5 UDS services demo](m5/demo_m5_uds_services.md).
- [x] M6 UDS DataIdentifier services, 0x22 / 0x2E
  - [x] **M6.1 — Define the DID boundary:** agreed on the initial DID catalog, read/write access, multi-DID reads, in-memory write behavior, session rules, and negative responses. See the [M6 DID boundary](m6/m6_did_services.md).
  - [x] **M6.2 — Build the DID services:** implemented ReadDataByIdentifier (`0x22`) and WriteDataByIdentifier (`0x2E`) against the agreed DID model; added unit/integration tests and a dedicated M6 demo. See the [M6 DID services guide](m6/m6_did_services.md) and [M6 DID services demo](m6/demo_m6_did_services.md).
- [x] M7 UDS DTC services, 0x19 / 0x14
  - [x] **M7.1 — Define the DTC boundary:** agreed on symbolic DTC configuration, supported ReadDTCInformation (`0x19`) subfunctions and status-mask filters, ClearDiagnosticInformation (`0x14`) scope, runtime clear behavior, session rules, and negative responses. See the [M7 DTC boundary](m7/m7_dtc_services.md).
  - [x] **M7.2 — Build the DTC services:** implemented the agreed DTC model and `0x19`/`0x14` behavior; added configuration, unit, and integration tests plus a dedicated M7 demo. See the [M7 DTC services guide](m7/m7_dtc_services.md) and [M7 DTC services demo](m7/demo_m7_dtc_services.md).
- [x] M8 UDS SecurityAccess, 0x27
  - [x] **M8.1 — Define the SecurityAccess boundary:** define the simulator security level, seed/key exchange, per-connection authorization, protected DID operation, state reset behavior, and negative responses. See the [M8 SecurityAccess guide](m8/m8_security_access.md).
  - [x] **M8.2 — Build the SecurityAccess service:** implement the simulator-only `0x27` exchange, guard writable DID access, and add dispatcher/TCP tests and a live demo. See the [M8 SecurityAccess guide](m8/m8_security_access.md) and [M8 SecurityAccess demo](m8/demo_m8_security_access.md).
- [x] M9 Python tester and integration tests
  - [x] **M9.1 — Define the tester boundary:** keep the standard-library client local to the simulator, validate DoIP framing and ACK/UDS response sequencing, and avoid arbitrary UDS or key-guessing modes. See the [M9 Python tester guide](m9/m9_python_tester.md).
  - [x] **M9.2 — Build the tester and integration test:** add the Python smoke-test CLI, configurable loopback/ephemeral server ports, and a CTest integration test. See the [M9 Python tester demo](m9/demo_m9_python_tester.md).
- [ ] M10 native and Docker deployment, CodeQL, Trivy. See the [M10 container and security plan](m10/m10_container_security_plan.md).
  - [x] **M10.1 — Define the deployment boundary:** describe native `.deb`/`systemd` and Docker deployment, networking, security scanning, and verification. See the [M10.1 deployment boundary](m10/m10_1_deployment_boundary.md).
  - [ ] **M10.2 — Native Debian/Ubuntu deployment:** package the server as an `amd64` `.deb` with a `systemd` service, reuse the graceful `SIGTERM` shutdown added in M10.3 for `systemd` stop, and verify package/service lifecycle on native Linux/Ubuntu (`amd64`). ARM CI and embedded-board deployment live in a separate downstream repository.
  - [x] **M10.3 — Docker deployment:** build a non-root runtime image, test TCP/UDP behavior and SIGTERM shutdown, and document the two-container user-defined subnet. See the [M10.3 Docker demo](m10/demo_m10_3_docker.md).
  - [ ] **M10.4 — Security scanning and documentation:** CodeQL and Trivy are implemented with downloadable SARIF reports. The [M10.4 security scanning guide](m10/m10_4_security_scanning.md) explains what each tool checks and how to read the results. Final release documentation remains open until M10.2 is complete.

M3 completed the UDP vehicle-identification flow, from independently tested
payload and configuration components to end-to-end discovery. M4.1–M4.5 are
complete, adding TCP transport, message framing, routing activation,
diagnostic-message acknowledgement, and the integrated TCP diagnostic flow.
M5.1 defined and reviewed the UDS boundary; M5.2 implemented the three initial
services under one milestone and one dedicated demo. M6.1 defined the DID
boundary; M6.2 implemented `0x22` and `0x2E` with a dedicated guide and demo.
M7.1 defined the symbolic DTC boundary; M7.2 implemented status-filtered
`0x19` reads and `0x14` clear-all with configuration, tests, and a dedicated
demo. M8.1 defined the simulator-only SecurityAccess boundary; M8.2 implements
`0x27` and uses its per-connection authorization to guard DID writes. M9 adds a
loopback-only Python tester and launches it against an isolated server process
in CTest. M10.1 defines the deployment boundary and M10.3 completes Docker
deployment for `amd64`. M10.4 security scans are in place; M10.2 native
deployment and final release documentation remain open.
