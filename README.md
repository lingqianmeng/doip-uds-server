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

**Prerequisites**

- Docker Engine or Docker Desktop running Linux containers. The demo is
  verified on `amd64`.
- Python 3.7+ installed where you run the tester: Windows or WSL2/Linux.
- Internet access for the image build and TCP and UDP port 13400 free on the
  Docker host.
- A local checkout. Run commands from the repository root in each shell.

Keep the demo on loopback; do not connect it to a real vehicle network.
No host C++ compiler, CMake, or Wireshark is needed.

```text
docker build -t doip-uds-server:m10 .
docker run -d --name doip-uds -p 127.0.0.1:13400:13400/tcp -p 127.0.0.1:13400:13400/udp doip-uds-server:m10
docker logs doip-uds
```

Once the log shows `Listening for DoIP`, choose one of the following shells
to run the TCP diagnostic demo and UDP discovery check. Both scripts connect
to `127.0.0.1`, so the published ports must be reachable on that shell's
loopback interface.

**Windows PowerShell** (for example, with Docker Desktop):

```powershell
python .\tools\doip_tester.py demo --port 13400
python .\tests\integration\test_doip_udp_smoke.py --port 13400
```

**WSL2 or Linux** (use the same WSL2 distro if Docker Engine runs inside it):

```bash
python3 tools/doip_tester.py demo --port 13400
python3 tests/integration/test_doip_udp_smoke.py --port 13400
```

The TCP demo should report successful routing activation and print the ECU's
VIN. The UDP check verifies unicast discovery, not LAN broadcasts.

When finished, stop and remove the container from the shell you used to start it:

```text
docker stop doip-uds
docker rm doip-uds
```

See the [full Docker demo](docs/m10/demo_m10_3_docker.md) for expected
output, networking, and troubleshooting.
