# m10_container_security_plan

## Status and goal

This plan tracks M10 deployment milestones: a native Debian package with a
`systemd` service, a Docker image, and automated CodeQL and Trivy scanning.
M10.3 is done for `amd64`; verification is recorded in that section. The
M10.2 and M10.4 sections describe their planned work and acceptance criteria.

## M10.1 - Define the boundary

See the [M10.1 deployment boundary](m10_1_deployment_boundary.md) for the
package, container, networking, and verification scope, including an overview of
[`amd64`, `.deb`, and `systemd`](m10_1_deployment_boundary.md#key-deployment-concepts-amd64-deb-and-systemd)
and a side-by-side comparison of
[Native (M10.2) vs. Docker (M10.3)](m10_1_deployment_boundary.md#why-two-deployments-native-m102-vs-docker-m103).

- Build and test natively on the target first, then package the executable,
  configuration, and `systemd` service as a `.deb`. Practice installation,
  automatic startup, logs, upgrades, and removal.
- Use a multi-stage Docker build: build and test in one stage, then copy the
  server and default ECU configuration into a small Debian-slim runtime image.
- Run the server as a non-root user and expose TCP and UDP port 13400. Keep
  configuration replaceable at runtime.
- Practice both deployments on 64-bit Debian or Ubuntu (`amd64`), using the
  corresponding `amd64` `.deb` and container artifacts.
- Keep cross-compilation, ARM CI, and embedded board deployment (such as
  Raspberry Pi or CoreMP135) out of this repository; they are handled in a
  separate downstream deployment repository that consumes tagged releases of
  `doip-uds-server`.
- Keep image signing and registry publishing out of scope unless explicitly
  added.
- On Linux or WSL2 Ubuntu, run the server and tester as two containers on
  one user-defined Docker network. Configure the server IP and announcement
  destination in the ECU configuration, and capture the bridge. Run only one
  deployment at a time to avoid conflicts on port 13400.

## M10.2 - Native Debian/Ubuntu deployment (`amd64`)

- Target native 64-bit Debian/Ubuntu (`amd64`) as the M10.2 validation platform
  for `doip-uds-server` `v1.0.0`. ARM cross-compilation, ARM CI, and
  embedded-board deployment (e.g., M5Stack CoreMP135 or Raspberry Pi) are out of
  scope for this repository and maintained in a separate downstream deployment
  repository.
- Reuse the graceful `SIGTERM` handling introduced in M10.3 for `systemd`
  stop and test orderly service shutdown.
- Add CMake install and CPack `.deb` rules for an `amd64` package containing
  `doip_server`, administrator-editable default configuration
  (`/etc/doip-uds-server/ecu_config.json` as a Debian conffile), and a `systemd`
  unit. Keep package install/upgrade from unexpectedly enabling or starting
  the service; run it as a dedicated unprivileged user.
- Add focused Linux (`amd64`) CI coverage for package creation, installation,
  `systemd` service lifecycle where available, config preservation on upgrade,
  removal/purge behavior, UDP vehicle identification, and the existing Python
  TCP diagnostic tester.
- Verify on native Ubuntu/Debian (`amd64`): install, start, status, logs, TCP
  diagnostics, UDP discovery, stop, upgrade, removal, and purge. Record the OS
  release, Debian architecture (`amd64`), and observed results.

**Done when:** the `amd64` `.deb` builds cleanly from CMake/CPack; CI and native
Ubuntu/Debian checks confirm service lifecycle, unprivileged execution, and
conffile preservation across upgrade/removal/purge; TCP diagnostics and UDP
checks pass; and `systemd` stop triggers clean `SIGTERM` shutdown.

## M10.3 - Docker deployment

**Status:** Done for `amd64`. GitHub Actions CI builds the image and runs the
loopback Docker smoke test. The operator setup is two containers on a
user-defined subnet, from native Linux or from Ubuntu on WSL2. The tester
discovers the server IP from the announcement's UDP source address and then
opens TCP. `docker stop` shuts the container down gracefully. Since PR #43,
a failed startup broadcast is non-fatal: the server logs a
`[VAM startup] Warning` and keeps running.
The [M10.3 Docker demo](demo_m10_3_docker.md) records the commands.

ARM builds and embedded-board deployment live in a separate downstream
repository. Multi-host LAN broadcast validation across physical hosts remains an
optional network check and is not claimed as done.

- Add graceful `SIGTERM` handling alongside `SIGINT`; Docker stop sends
  `SIGTERM` to the container's main process.
- Add a multi-stage `Dockerfile` and `.dockerignore`. Build and test in the
  builder stage; keep the runtime image small, use the explicit config path,
  and run as a non-root user.
- Support replacing the config at runtime, for example with a read-only bind
  mount. Document that config changes take effect after restart and simulator
  DID/DTC changes are not persisted.
- Add CI to build and run the image, exercise TCP diagnostics using the
  loopback-only Python tester, verify non-root execution and graceful
  `docker stop`, and check UDP request/reply.
- On Linux or WSL2, run the two-container subnet procedure and capture the
  bridge. Separately verify LAN broadcasts on target hardware and document
  platform limits. Port publishing is not the discovery check.

**Done when:** the image builds for the selected target architecture, runs
with the documented config and non-root identity, passes diagnostic and
shutdown checks, and its UDP/networking behavior is recorded. Those criteria
are met for `amd64`, with the hardware follow-ups above still open.

### M10.3 CI build issue: GCC 12 vector warnings

The Docker builder uses Debian Bookworm and GCC 12. During the optimized
Release build (`-O3`), GCC reported `-Warray-bounds` and
`-Wstringop-overflow` errors in libstdc++ while compiling test helpers that
assembled DoIP messages by appending payload ranges to `std::vector<uint8_t>`
with `vector::insert`. The project treats warnings as errors, so these
diagnostics stopped the image build even though the vector operations were
valid and no runtime bounds defect was identified.

The first failure was in `tests/unit/test_tcp_transport.cpp`. Reserving vector
capacity did not avoid the diagnostic; it moved to the next range insertion.
Changing that helper to allocate the complete message size and copy the header
and payload into their final ranges let compilation proceed, where the same
pattern surfaced in `tests/unit/test_vehicle_identification_handler.cpp` and
then in the TCP diagnostic-flow, diagnostic-message, and routing-activation
integration helpers. Each build stopped at its first failing translation
unit, which is why the failures appeared successively rather than together.

All affected test helpers now allocate the final size up front and use
`std::copy`. CI run `45502435451` passed the debug, release, and Docker
build/smoke-test jobs at commit `f2b4004`. This was a GCC 12 optimized-build
compatibility issue in test message construction, not a server runtime
failure.

## M10.4 - Security scanning and release documentation

**Status:** In progress. The CodeQL and Trivy workflows are implemented;
native deployment documentation depends on M10.2, and final release
documentation remains open.

See the [M10.4 security scanning guide](m10_4_security_scanning.md) for what
each tool checks, examples of findings, and where to download the reports.

- Add a CodeQL workflow for C++ and Python on pushes, pull requests, and a
  weekly schedule. Use a manual CMake build for C++ and minimal workflow
  permissions.
- Add Trivy scans for repository files and the built container image. Fail on
  fixable HIGH and CRITICAL findings and upload SARIF results to the GitHub
  Security tab where code scanning is available.
- Complete the deployment guide and demos for native and Docker use, including
  build/install/run/upgrade/removal commands, networking experiments, known
  limitations, and the security scan workflows. Update README and roadmap links.

The workflows are `.github/workflows/codeql.yml` and
`.github/workflows/trivy.yml`. CodeQL analyzes C++ (via a manual CMake
Release build with tests disabled) and Python on pushes and pull requests
targeting `main`, weekly, and on manual dispatch, writes per-language SARIF
outputs (`codeql-results/c-cpp.sarif`, `codeql-results/python.sarif`), and
publishes them as per-run workflow artifacts (`codeql-c-cpp-sarif`,
`codeql-python-sarif`). Trivy scans repository files
(`vuln,misconfig,secret`) and the built Docker image (`vuln`) on the same
triggers, prints a table summary in the Actions log, fails on fixable HIGH and
CRITICAL findings, attaches the `.sarif` files as workflow artifacts on every
run, and uploads separate SARIF categories (`trivy-filesystem` and
`trivy-image`) to GitHub Code Scanning. Code-scanning SARIF uploads are
skipped on fork pull requests, which do not receive `security-events: write`.

**Done when:** both scanning workflows run on the intended triggers, findings
are gated and uploaded as specified, and the docs describe both deployment
paths and distinguish verified results from hardware-dependent checks.

## Completion criteria

- M10.3 is done for `amd64`. M10.2 (native Debian/Ubuntu `amd64` `.deb` +
  `systemd`) and M10.4 (final release documentation) remain open for `v1.0.0`.
- ARM CI and embedded-board deployment are handled in a separate downstream
  repository. Multi-host LAN broadcast checks are not claimed until verified on
  separate hosts.
