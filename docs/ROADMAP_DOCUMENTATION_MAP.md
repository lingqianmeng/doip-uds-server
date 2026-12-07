# Roadmap and documentation map

This index connects steps from the [project roadmap](ROADMAP.md) to their
detailed guides and records which merged pull requests introduced or later
updated those guides.
It is a map of the current documentation, not a promise that every PR has a
separate document. This file is the index and stays at the top of `docs/`.
The milestone guides and demos are linked from the tables below.

Each milestone has its own folder, `docs/m<major>/`; for example, `docs/m4/`
holds every M4.1–M4.5 guide and demo. Add new guides and demos to their
milestone folders, and link across folders with relative paths such as
`../m6/m6_did_services.md`.

Demo documents follow the pattern `demo_m<major>_<minor>_<topic>.md`; their
headings use the same lowercase underscore-separated name without `.md`.
Milestone guides follow `m<major>_<minor>_<topic>.md` with matching headings.
For milestones without a minor number, omit that segment (for example,
`m2_doip_header_codec.md`).

## Implemented milestones

| Roadmap step | Guide | Documentation history |
|---|---|---|
| M1 — Project setup and CI | [demo_m1_native_build](m1/demo_m1_native_build.md) | Initial project setup and build instructions were introduced in PR #1. The native build and test walkthrough now has its own demo note. |
| M2 — DoIP generic-header codec | [m2_doip_header_codec](m2/m2_doip_header_codec.md) | Guide added in PR #4 after implementation PR #3. |
| M3.1 — Vehicle-identification payload codec | [m3_1_vehicle_identification_codec](m3/m3_1_vehicle_identification_codec.md) | Guide added with implementation PR #6; standards alignment and guide updates followed in PR #7. |
| M3.2 — ECU identity configuration | [m3_2_ecu_identity_configuration](m3/m3_2_ecu_identity_configuration.md) | Guide added with implementation PR #8. PRs #31 and #32 note the `dids` and `dtcs` configuration fields that M6 and M7 load. |
| M3.3 — UDP transport | [m3_3_udp_transport](m3/m3_3_udp_transport.md) | UDP listener guide from PR #9, expanded in PR #10. PR #43 documents best-effort startup announcements: a failed send logs a `[VAM startup] Warning` and the server keeps running. |
| M3.4 — Vehicle-identification request handler | [m3_4_vehicle_identification_handler](m3/m3_4_vehicle_identification_handler.md) | Request-handler guide from PR #11, updated in PR #12. PR #43 notes that a failed identification-response send is logged and stops the server only when the UDP socket itself is unusable. |
| M3.5 — UDP discovery integration and usage | [m3_3_udp_transport](m3/m3_3_udp_transport.md), [m3_4_vehicle_identification_handler](m3/m3_4_vehicle_identification_handler.md), and [demo_m3_5_udp_discovery](m3/demo_m3_5_udp_discovery.md) | PR #12 updated the guides and README. The demo, added in PR #15, records the Scoop Wireshark loopback capture and VIR/VAM steps. PR #43 documented the startup-broadcast warning. |
| M4.1 — TCP transport | [m4_1_tcp_transport](m4/m4_1_tcp_transport.md) and [demo_m4_1_tcp_connections](m4/demo_m4_1_tcp_connections.md) | Guide and demo added in PR #17. Adds the TCP listener, concurrent connection lifecycle, transport tests, and a capture/demo variant that preserves the original UDP guide. |
| M4.2 — TCP message framing | [m4_2_tcp_message_framing](m4/m4_2_tcp_message_framing.md) and [demo_m4_2_tcp_message_framing](m4/demo_m4_2_tcp_message_framing.md) | Guide added in PR #19 and demo in PR #20. Adds bounded DoIP stream framing with tests, plus its own PowerShell walkthrough for fragmented, coalesced, and oversized messages. |
| M4.3 — Routing activation | [m4_3_routing_activation](m4/m4_3_routing_activation.md) and [demo_m4_3_routing_activation](m4/demo_m4_3_routing_activation.md) | Guide and demo added in PR #25; demo updated in PR #26. Adds version-0x02 routing-activation codecs, per-connection state, response policy, TCP connection-level tests, and a dedicated activation demo. |
| M4.4 — Diagnostic-message transport | [m4_4_diagnostic_message_transport](m4/m4_4_diagnostic_message_transport.md) and [demo_m4_4_diagnostic_message_transport](m4/demo_m4_4_diagnostic_message_transport.md) | Guide and demo added in PR #27. Adds activated-session and logical-address checks, diagnostic ACK/NACK responses, preserved UDS payload handoff, tests, and a dedicated transport demo. |
| M4.5 — TCP diagnostic flow integration and usage | [m4_5_tcp_diagnostic_flow](m4/m4_5_tcp_diagnostic_flow.md) and [demo_m4_5_tcp_diagnostic_flow](m4/demo_m4_5_tcp_diagnostic_flow.md) | Guide and demo added in PR #28. Verifies activation and diagnostic ACK on one TCP connection with an integration test and dedicated live demo. |
| M5 — UDS dispatcher and basic services | [m5_uds_dispatcher](m5/m5_uds_dispatcher.md) and [demo_m5_uds_services](m5/demo_m5_uds_services.md) | Guide and demo added in PR #30. Adds per-connection diagnostic-session state, SessionControl, TesterPresent, simulated ECUReset, tests, and one dedicated services demo. |
| M6 — UDS DataIdentifier services | [m6_did_services](m6/m6_did_services.md) and [demo_m6_did_services](m6/demo_m6_did_services.md) | Guide and demo added in PR #31. Defines the DID boundary, reads configured VIN and writable DIDs, supports extended-session writes with process-local state, and includes unit/integration tests and a live demo. |
| M7 — UDS DTC services | [m7_dtc_services](m7/m7_dtc_services.md), [m7_supported_dtcs](m7/m7_supported_dtcs.md), and [demo_m7_dtc_services](m7/demo_m7_dtc_services.md) | Guide and demo added in PR #32; the supported-DTC catalog followed in PR #33. Documents the supported symbolic simulator-only DTCs, implements status-filtered `0x19` count/list and extended-session `0x14` clear-all, and includes configuration, unit/integration tests, and a live demo. |
| M8 — UDS SecurityAccess | [m8_security_access](m8/m8_security_access.md) and [demo_m8_security_access](m8/demo_m8_security_access.md) | Guide and demo added in PR #34; demo updated in PR #35. Defines and implements a simulator-only `0x27` seed/key exchange with per-connection authorization for writable DID access, plus unit/TCP tests and a loopback demo. |
| M9 — Python DoIP tester | [m9_python_tester](m9/m9_python_tester.md) and [demo_m9_python_tester](m9/demo_m9_python_tester.md) | Guide and demo added in PR #36; demo updated in PR #37. Adds a loopback-only standard-library tester, validates DoIP framing and ACK/UDS sequencing, and runs it against an isolated server process in CTest. |
| M10.1 — Deployment boundary | [m10_1_deployment_boundary](m10/m10_1_deployment_boundary.md) | Guide added in PR #39. Defines the native package, container, networking, security, and verification scope, explains `amd64`/`.deb`/`systemd`, and compares the M10.2 native and M10.3 Docker environments. PR #43 records that a refused broadcast is logged and is not a startup failure. Package and security-scan work remain in M10.2 and M10.4. |
| M10.3 — Docker deployment | [demo_m10_3_docker](m10/demo_m10_3_docker.md) and [m10_container_security_plan](m10/m10_container_security_plan.md) | Done for `amd64`. PR #41 adds the image and the loopback demo. PR #44 added the Linux and WSL2 run, check, lifecycle, and networking steps, and PR #45 merged them into that demo. PR #43 records the non-fatal startup-broadcast warning. PR #54 makes the two-container user-defined subnet, with ECU `bind_address` / `broadcast_address` and tester discovery, the only container setup. The plan, added in PR #38, also tracks open M10.2 and M10.4 work. ARM CI and embedded-board deployment are handled in a separate downstream repository. |

The M3 breakdown was first recorded in the README in PR #5 and now lives in
the [project roadmap](ROADMAP.md). The README remains the top-level overview
and setup guide.

## Upcoming roadmap steps

M10 remains open: M10.2 is upcoming and M10.4 is in progress. Both are tracked
in the [M10 container and security plan](m10/m10_container_security_plan.md).

| Roadmap step | Guide | Status |
|---|---|---|
| M10.2 — Native Debian/Ubuntu deployment | [m10_container_security_plan](m10/m10_container_security_plan.md) | Upcoming. The plan describes the `amd64` `.deb` package and `systemd` service. |
| M10.4 — Security scanning and release documentation | [m10_4_security_scanning](m10/m10_4_security_scanning.md) and [m10_4_repo_automation](m10/m10_4_repo_automation.md) | In progress. PR #48 added CodeQL and Trivy; PRs #49 and #50 added downloadable reports. Issue #74 adds Dependabot, release-notes config, and repository settings documented in `m10_4_repo_automation`. Final release docs remain open until M10.2 is complete. |

M5 through M9 were
each delivered as one milestone in two sub-milestones: a boundary-definition
phase followed by implementation with one guide and one dedicated demo. When a
step is implemented, add or update its guide and update this table in the same
PR.
A dedicated guide is useful when a feature needs more explanation than belongs
in the README; it does not need to be created for every small PR.

## How to verify the history

From the repository root, inspect documentation changes with:

```sh
git log --oneline --name-status -- docs README.md
```

`A` means a guide was added, `M` that an existing document was updated, and
`R` that a document was renamed or moved. PR #21 renamed the guides to the
current `m*`/`demo_*` pattern, and PR #46 moved them into the per-milestone
folders. To trace one document across these renames, pass its current path
with `--follow`:

```sh
git log --follow --oneline --name-status -- docs/m4/m4_2_tcp_message_framing.md
```

The PR references above come from the corresponding merge commit subjects in
the repository history.
