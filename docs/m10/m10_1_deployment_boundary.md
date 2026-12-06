# m10_1_deployment_boundary

## Status and scope

M10.1 defines the intended deployment boundary. The package, image, service,
and security workflows are split across M10.2 (native Debian), M10.3
(Docker), and M10.4 (security scanning and release documentation). Both
deployments use the same simulator source and configuration format. The
[M10 plan](m10_container_security_plan.md) records the implementation
sequence, status, and completion criteria.

The target for this repository is a 64-bit Linux system: native Debian or Ubuntu
on `amd64` (plus Linux containers on `amd64`). ARM cross-compilation, ARM CI,
and embedded board deployment (such as Raspberry Pi or CoreMP135) are
intentionally split into a separate downstream deployment repository that
consumes tagged releases of `doip-uds-server`.
Use an isolated development network, not a real vehicle network. The
simulator's deterministic SecurityAccess is not production security.

## Key deployment concepts: `amd64`, `.deb`, and `systemd`

- **`amd64` (CPU architecture):** The 64-bit x86 instruction set (`x86_64`) used
  by Intel/AMD Linux hosts, Ubuntu on WSL2, and standard GitHub Actions
  `ubuntu-24.04` runners. C++ compiles directly to CPU machine code, so an
  `amd64` binary runs natively on x86-64 Linux hosts but not on ARM boards
  (`arm64` Raspberry Pi or `armhf` CoreMP135). Scoping this repository to
  `amd64` allows native builds, packaging, and CI verification without
  cross-compilers or target boards; ARM builds live in the separate downstream
  deployment repository.
- **`.deb` (Debian/Ubuntu package):** The native software installer format for
  Debian and Ubuntu, managed by `dpkg` and `apt`. For M10.2, the `.deb` bundles
  the compiled `doip_server` binary, the default `/etc/doip-uds-server/ecu_config.json`
  marked as a Debian `conffile` (preserving local administrator edits across
  upgrades and normal removal, and removing package-managed config only on
  purge), the `systemd` unit file, runtime-only dependency metadata (such as
  `libstdc++6`, without compilers or test frameworks), and maintainer scripts
  that create the dedicated unprivileged system user.
- **`systemd` (Linux service manager):** The standard background service manager
  on modern Debian and Ubuntu. The `doip-uds-server.service` unit runs
  `doip_server` with an explicit `--config` path under the dedicated non-root
  user, waits for networking, routes `stdout`/`stderr` to `journalctl`, and
  sends `SIGTERM` on `systemctl stop` for graceful shutdown.

## Why two deployments: Native (M10.2) vs. Docker (M10.3)

Both M10.2 and M10.3 run the same C++17 `doip_server` executable and JSON
configuration format on `amd64` Linux, but they serve different operator setups:

- **Docker (M10.3)** runs the server inside a minimal `debian:bookworm-slim`
  (`amd64`) container hosted on native Linux or Ubuntu on WSL2, sharing the host
  Linux kernel. Only `libstdc++6` is installed in the runtime stage (all build
  and test tools stay in the discarded build stage). `doip_server` runs directly
  as PID 1 under non-root user `65532:65532` (with no `systemd`), inside its
  own isolated network namespace connected via `veth` to the `doipnet` bridge
  (`169.254.0.0/16`). This gives a reproducible two-container virtual network on
  one machine for demos, CI smoke tests, and `dumpcap` packet capture without
  installing services onto the host.
- **Native `.deb` + `systemd` (M10.2)** installs and manages `doip_server`
  directly on a Debian or Ubuntu host with no Docker runtime required. It
  exercises standard Linux system administration: package installation,
  `systemd` lifecycle (`start`, `stop`, `restart`, `enable`), `journalctl`
  logging, conffile preservation across upgrades, and clean removal/purge.

| Dimension | M10.3 — Docker | M10.2 — Native `.deb` + `systemd` |
|---|---|---|
| Architecture | `amd64` | `amd64` |
| Runtime OS | Isolated `debian:bookworm-slim` container (shares host kernel) | Directly on the host Debian/Ubuntu OS |
| Packaging | Multi-stage Docker image (`Dockerfile`) | `.deb` package built by CPack (`dpkg` / `apt`) |
| Service manager | Docker Engine (`docker run` / `docker stop`) | `systemd` (`systemctl start` / `stop` / `enable`) |
| Runtime user | Numeric non-root `65532:65532` | Dedicated Linux system user |
| Configuration | Default baked into image; overridden via read-only bind mount (`-v ...:ro`) | `/etc/doip-uds-server/ecu_config.json` edited on host (Debian `conffile`) |
| Networking | Isolated network namespace on custom `doipnet` bridge | Host network stack directly (`127.0.0.1` or host LAN IP) |
| Logs | `docker logs doip-uds` | `journalctl -u doip-uds-server` |
| Graceful shutdown | `docker stop` sends `SIGTERM` to PID 1 | `systemctl stop` sends `SIGTERM` to service process |

## Existing behavior and implementation gap

The current CMake build produces `doip_server` and runs C++ unit and
integration tests, the Python tester integration test, and, on Unix-like
systems, a `SIGTERM` shutdown test through CTest. CMake does
not yet define an installation or Debian package. The existing CI runs debug
and release builds on Ubuntu and a Docker image smoke test. It does not yet
build the Debian package.

The server loads ECU identity, DID initial values, and synthetic DTCs from a
JSON file at startup. By default the path is relative to the working directory.
The deployment artifacts must provide and explicitly select a readable config
file. Invalid or missing configuration must remain a visible startup failure,
not silently fall back to another file.

## Native deployment

- Build the C++17 server and run the existing tests on the target. Package the
  executable, default ECU configuration, and a `systemd` unit in a `.deb`
  built for the target architecture. Include required runtime dependencies;
  build tools and test dependencies are not runtime requirements.
- Use an explicit absolute configuration path in the service, rather than
  relying on the current working directory. Install the configuration as an
  administrator-editable Debian configuration file, preserving local changes
  on upgrade using Debian conffile behavior.
- Run the service as a dedicated unprivileged user. The service should not
  require write access to its configuration. Log to standard output and
  standard error for inspection through the journal.
- Make starting and enabling the service an explicit administrator action,
  so installation alone does not unexpectedly expose a network listener.
  An upgrade must not unexpectedly start or enable a previously stopped or
  disabled service.
  Document install, start, enable, status, logs, stop, upgrade, removal, and
  purge. Normal removal retains configuration; purge removes package-managed
  configuration.
- Changes to DIDs and DTCs are process-local simulator state, not persistent
  deployment data. Restarting reloads the configured initial values.

## Container deployment

- Use a multi-stage build: compile and run tests in a build stage, then copy
  the executable and default configuration into a Debian-slim runtime image
  with its required runtime libraries. Exclude build output, captures, the
  local PDF, and other nonessential files from the build context.
- Run as a non-root user and use an explicit configuration path. Allow an
  operator to replace the configuration at runtime, for example with a
  read-only bind mount. The container does not persist DID or DTC changes.
  The mounted file must be readable by the container user; the guide must
  explain that changing it takes effect after a restart.
- On the target, build and run the image for its architecture. Image signing
  and publishing to a registry are outside M10.

## Networking and shutdown

The current server defaults to `0.0.0.0`, TCP and UDP port `13400`, and a
configuration path relative to its working directory. It supports explicit
`--config`, `--bind-address`, `--tcp-port`, and `--udp-port` arguments.
Deployment must pass an explicit configuration path; choose a bind address and
firewall appropriate to the isolated test network. Do not run both deployment
variants on the same address and ports at once.

The container procedure is two containers on one user-defined Docker network,
run from native Linux or from Ubuntu on WSL2. `bind_address` and
`broadcast_address` in the ECU configuration select the server IP and the
startup announcement destination. The server container is started with
`--ip` equal to `bind_address`. The tester container sends a
vehicle-identification request to `broadcast_address`, reads the server IP
from the UDP source address, and opens TCP to that IP. The announcement
payload has no IP field. The [M10.3 Docker demo](demo_m10_3_docker.md)
records the commands, the bridge capture, and the platform limits.
A refused broadcast or response send is logged and is not a startup failure.
Publishing a host port is not how this setup discovers the server. An
isolated CI loopback check is useful, but is not this two-container run and
is not evidence that discovery works across a LAN.

The server handles both `SIGINT` and `SIGTERM`; graceful `SIGTERM` shutdown
is covered by the M10.3 Linux test and Docker smoke test. M10.2 should verify
that `systemd` stop uses the same graceful shutdown behavior.

## CI, security, and acceptance

- Keep the existing CMake/CTest suite and add native package and image builds
  and smoke tests in CI. Install the package in a suitable isolated Linux
  environment, exercise the service lifecycle where `systemd` is available,
  and verify configuration upgrade/removal behavior. Verify the `amd64` target
  architecture on native Debian/Ubuntu or CI runners; report any checks not
  run in the current environment rather than overclaiming verification. ARM
  target builds and hardware validation live in the separate ARM deployment
  repository.
- Run the Python tester against each locally reachable deployment for TCP
  diagnostics. On the container network it discovers the server first. Check
  UDP discovery separately, including a real LAN peer for broadcast behavior
  beyond the container subnet.
  Verify clean shutdown and port release for both variants.
- The Docker CI smoke test verifies non-root execution, loopback TCP
  diagnostics, UDP unicast request/reply, and clean SIGTERM shutdown against
  the default bind address. It does not replace the two-container subnet
  demo, `systemd` lifecycle, or multi-host LAN broadcast checks.
- Run CodeQL for C++ and Python on pushes, pull requests, and a weekly
  schedule, using a manual CMake build for C++. Run Trivy against repository
  files and the image; fail for fixable HIGH and CRITICAL findings. Upload
  SARIF even when a scan finds issues, where GitHub code scanning is available.
  Use the workflow permissions needed for checkout and security-result upload.
- Document commands and observed results for both deployments, including
  network limitations. Hardware-dependent checks remain outstanding until
  actually run on the target.

## M10 verification checklist

Record the operating system, architecture, network mode, commands, and outcome
for each applicable check. The package and image must be built from the same
revision. Use the default configuration for the existing Python tester, or
provide compatible logical-address options.

| Area | Expected observation |
|---|---|
| Build | CMake/CTest passes; the `.deb` and image build for the tested architecture. |
| Native lifecycle | A fresh install does not start or enable the service; an explicit start runs as the dedicated non-root user and diagnostics succeed. Stop releases the ports. |
| Native upgrade/removal | A locally edited config survives upgrade and normal removal; purge removes the package-managed config. The upgrade does not start or enable a service that was stopped or disabled. |
| Container lifecycle | The default image starts as non-root on the configured bind address, the tester container completes discovery and diagnostics, and stop terminates gracefully without a forced kill. |
| Configuration | Both deployments load an explicitly selected custom config after restart; missing or invalid config causes a visible startup failure. |
| UDP | Verify a vehicle-identification request and response for each deployment. For the container, capture startup announcements on the user-defined bridge and complete subnet-broadcast discovery from the tester container. A separate LAN peer is still required for native and host-network broadcast checks. |
| CI and security | CI builds and smoke-tests both artifacts, CodeQL runs for both languages, and Trivy reports and gates findings according to the policy above. SARIF upload is attempted where supported. |

For the container, the tester container discovers the server as described in
the M10.3 demo. On the same computer as a native service, the tester's
default target is `127.0.0.1`. Reaching a remote Linux host from another machine
uses `--host` or `--discover`. A separate LAN peer is still needed for
multi-host broadcast checks. If
`systemd` or GitHub code scanning is unavailable, record
the corresponding checks as outstanding rather than reporting them as passed.
