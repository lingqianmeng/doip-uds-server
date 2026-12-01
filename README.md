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
docs/                   Guides and demos, one folder per milestone
```

See the [project roadmap](docs/ROADMAP.md) for milestone progress and the
[documentation map](docs/ROADMAP_DOCUMENTATION_MAP.md) for guides, demos,
and their PR history.

## Quick start: Docker demo

Start the simulated ECU in Docker **from a WSL2 or native Linux shell**.
Run the Python tester on the same computer, either from the Windows host
or from WSL2/Linux. No separate ECU, Raspberry Pi, or vehicle is needed.

| Computer | Docker server | Python tester |
| --- | --- | --- |
| Windows PC with WSL2 | Start from WSL2 using Docker Engine in that distro or Docker Desktop with WSL integration. | Windows PowerShell or WSL2. If Docker Engine runs inside WSL2, run the UDP check in that distro; Windows localhost forwarding supports TCP, not UDP. |
| Native Linux PC | Start from Linux using Docker Engine. | Linux shell on the same PC. |

**Prerequisites**

- Docker running Linux containers and available from your WSL2/Linux shell.
  The demo is verified on `amd64`.
- Python 3.7+ installed where you run the tester: Windows or WSL2/Linux.
- Internet access for the image build and TCP and UDP port 13400 free on the
  Docker host.
- A local checkout. Run commands from the repository root in each shell.

Keep the demo on loopback; do not connect it to a real vehicle network.
No host C++ compiler, CMake, or Wireshark is needed.

### 1. Start Server

From WSL2 or native Linux, build the image and start the container:

```bash
docker build -t doip-uds-server:m10 .
docker run -d --name doip-uds -p 127.0.0.1:13400:13400/tcp -p 127.0.0.1:13400:13400/udp doip-uds-server:m10
docker logs doip-uds
```

### 2. Python Tester

Once the log shows `Listening for DoIP`, choose one of the following shells
to run the TCP diagnostic demo and UDP discovery check. Both scripts connect
to `127.0.0.1`, so the published ports must be reachable on that shell's
loopback interface.

**Windows host (PowerShell):**

```powershell
python .\tools\doip_tester.py demo --port 13400
```

With Docker Desktop, you can also run the UDP check from PowerShell:

```powershell
python .\tests\integration\test_doip_udp_smoke.py --port 13400
```

**WSL2 or native Linux** (use the same shell environment as in step 1):

```bash
python3 tools/doip_tester.py demo --port 13400
python3 tests/integration/test_doip_udp_smoke.py --port 13400
```

The TCP demo should report successful routing activation and print the ECU's
VIN. The UDP check verifies unicast discovery, not LAN broadcasts.

### 3. Clean up

Back in the WSL2/Linux shell from step 1, stop and remove the container:

```bash
docker stop doip-uds
docker rm doip-uds
```

See the [full Docker demo](docs/m10/demo_m10_3_docker.md) for expected
output, networking, and troubleshooting.
