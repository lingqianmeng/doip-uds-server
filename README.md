<p align="center">
  <img alt="doip-uds-server — Isometric Automotive ECU and Ethernet DoIP/UDS Diagnostic Network" src="docs/images/banner-artwork.svg" width="100%">
</p>

<h1 align="center">doip-uds-server</h1>

<p align="center">
  <a href="https://github.com/lingqianmeng/doip-uds-server/actions/workflows/ci.yml"><img alt="CI" src="https://github.com/lingqianmeng/doip-uds-server/actions/workflows/ci.yml/badge.svg"></a>
  <a href="https://github.com/lingqianmeng/doip-uds-server/actions/workflows/codeql.yml"><img alt="CodeQL" src="https://github.com/lingqianmeng/doip-uds-server/actions/workflows/codeql.yml/badge.svg"></a>
  <a href="https://github.com/lingqianmeng/doip-uds-server/actions/workflows/trivy.yml"><img alt="Trivy Security Scan" src="https://github.com/lingqianmeng/doip-uds-server/actions/workflows/trivy.yml/badge.svg"></a>
  <br>
  <img alt="C++17" src="https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus&logoColor=white">
  <a href="#quick-start-docker-demo"><img alt="Docker" src="https://img.shields.io/badge/Docker-amd64-2496ED?logo=docker&logoColor=white"></a>
  <a href="LICENSE"><img alt="License: MIT" src="https://img.shields.io/badge/License-MIT-green"></a>
</p>

A C++17 project for building a simulated ECU diagnostic server using DoIP (ISO 13400-2) and UDS (ISO 14229-1), targeting native Linux/Ubuntu (`amd64`) and Docker. ARM CI and embedded-board deployment are maintained in a separate downstream deployment repository.

> **Current status:** UDP discovery, TCP diagnostics, UDS services, and the Python tester are implemented. Docker deployment is verified on `amd64`, and CodeQL and Trivy scans are in place. Native Debian/Ubuntu (`amd64`) deployment and final release documentation remain open.

## Architecture

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/architecture-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="docs/images/architecture-light.svg">
  <img alt="Architecture: a Python tester container and a C++17 server container, each a stack from UDS and DoIP down to TCP/UDP and its network namespace, linked by veth to the host bridge doipnet, which dumpcap records for Wireshark" src="docs/images/architecture-light.svg">
</picture>

A Python tester container and the C++17 server container run on one Linux
host and share its kernel. Each container has its own network namespace,
connected through a veth link to the host bridge `doipnet`. On each side, UDS
(ISO 14229-1) rides inside DoIP (ISO 13400-2), which rides on TCP and UDP port
13400. UDP carries vehicle announcements and discovery; TCP carries routing
activation and diagnostic messages. `dumpcap` runs on the host and records the
bridge for Wireshark. The [Quick start](#quick-start-docker-demo) runs this
exact setup.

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
docs/                   Guides and demos, one folder per milestone
```

See the [project roadmap](docs/ROADMAP.md) for milestone progress and the
[documentation map](docs/ROADMAP_DOCUMENTATION_MAP.md) for guides, demos,
and their PR history.

## Quick start: Docker demo

This demo runs the simulated ECU and a Python tester as two Docker containers
on a user-defined bridge network, `doipnet`. `dumpcap` records the bridge
traffic so you can open it in Wireshark. No separate ECU, Raspberry Pi, or
vehicle is needed. Do not connect the simulator to a real vehicle network.

```text
Linux shell (native Linux or Ubuntu on WSL2), Docker Engine
  doipnet bridge, 169.254.0.0/16, gateway 169.254.0.1
    doip-uds   server container   169.254.1.10
    tester     python:3 container 169.254.1.20
  dumpcap on the bridge interface -> captures/doip_m10_3_<UTC time>.pcapng
```

### Prerequisites

- A Linux shell: native Linux, or Ubuntu on WSL2. Everything runs in it,
  including Docker Engine. No Windows run step is needed.
- Docker Engine with Linux containers and internet access for the image build
  and the public `python:3` image.
- `sudo` and `dumpcap`, which comes from the `tshark` package:
  `sudo apt-get update && sudo apt-get install -y tshark`. If apt asks whether
  non-superusers may capture packets, answer **No**; the demo uses `sudo`.
- A checkout of this repository. Run all commands from its root.

### 1. Start Server

Run these in order. The capture cannot start before the network exists.

**1a. Build the image, create `doipnet`, and set `$iface`:**

```bash
docker build -t doip-uds-server:m10 .
docker network create --subnet 169.254.0.0/16 --gateway 169.254.0.1 doipnet
iface=$(docker network inspect -f '{{printf "br-%.12s" .Id}}' doipnet)
echo "$iface"
```

`$iface` must print a bridge name such as `br-0123456789ab`, not an empty line.

**1b. Start the capture.** Use this same terminal and leave it running:

```bash
mkdir -p captures
capture="captures/doip_m10_3_$(date -u +%Y%m%dT%H%M%SZ).pcapng"
touch "$capture"
sudo dumpcap -i "$iface" -w "$capture"
```

**1c. Configure addresses and start the server container.** The checked-in
`config/ecu_config.json` keeps open defaults (`0.0.0.0` and `255.255.255.255`).
For this `doipnet` demo, set `bind_address` and `broadcast_address` in
`config/ecu_config.json` (keeping the file readable by UID `65532`):

```json
"bind_address": "169.254.1.10",
"broadcast_address": "169.254.255.255"
```

Then start the server container in a second terminal, from the repository root:

```bash
docker run -d --name doip-uds \
  --network doipnet --ip 169.254.1.10 \
  -v "$PWD/config/ecu_config.json:/etc/doip-uds-server/ecu_config.json:ro" \
  doip-uds-server:m10
```

### 2. Python Tester

In the second terminal, run the tester container. It uses the public `python:3`
image, so it needs no separate build, and `--rm` deletes it when the script
exits:

```bash
docker run --rm --network doipnet --ip 169.254.1.20 \
  -v "$PWD":/w python:3 \
  python /w/tools/doip_tester.py demo --discover --broadcast 169.254.255.255
```

Expected output:

```text
Discovered ECU at 169.254.1.10:13400, logical address 0x1001
Routing activation succeeded: tester 0x0E00, ECU 0x1001
VIN: WVWZZZ00000000001
Initial DID F1A0: 00 00 00 00
Reject write in default session: 7F 2E 7E
Enter extended session: 50 03 00 32 01 F4
Reject write before SecurityAccess: 7F 2E 33
Request AirbagDeployment seed: 67 5F 00 00 12 34
Send simulator key 0x0000B7F7: 67 60
Write DID F1A0: 6E F1 A0
DID F1A0 readback: 11 22 33 44
Reject write to read-only VIN: 7F 2E 31
Configured DTC count: 10
```

### 3. Clean up

After the tester exits, stop the server and remove the network. `dumpcap` is
capturing on the bridge for `doipnet`, so it exits by itself once
`docker network rm` removes that bridge. Open the `.pcapng` file in Wireshark
afterwards.

```bash
docker stop doip-uds
docker rm doip-uds
docker network rm doipnet
```

The [M10.3 Docker demo](docs/m10/demo_m10_3_docker.md) has the full procedure:
reading the capture, the `tcpdump` alternative, the `iptables-legacy` rule for
bridges that drop traffic, and troubleshooting.
## License

This project is licensed under the [MIT License](LICENSE).
