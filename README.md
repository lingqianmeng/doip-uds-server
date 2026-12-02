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

The simulated ECU always runs in a Docker container on a Linux Docker host. No
separate ECU, Raspberry Pi, or vehicle is needed. Choose **one** of the
following setups. Each is standalone, with its own prerequisites and commands;
do not combine them.

| Setup | Server (Docker) | Python tester | Covers |
| --- | --- | --- | --- |
| **A** Windows PC, all in WSL2 | WSL2 | WSL2 | TCP demo and UDP check |
| **B** Windows PC, tester on Windows | WSL2 | Windows PowerShell | TCP demo only |
| **C** Native Linux PC | Linux | Linux | TCP demo and UDP check |

Every setup is verified on `amd64` and stays on loopback. Do not connect it to
a real vehicle network. No C++ compiler, CMake, or Wireshark is needed. Run
all commands from the repository root. Port 13400 (TCP and UDP) must be free,
and the image build needs internet access.

### Prerequisites per setup

**A: Windows PC, all in WSL2**

- WSL2 with a Linux distribution, and this repository checked out inside it.
- Docker Engine in that distribution, or Docker Desktop with WSL integration
  enabled for it.
- Python 3 (3.7+) in the WSL2 distribution.

**B: Windows PC, tester on Windows**

- Everything from setup A, except Python in WSL2 is not needed.
- Python 3.7+ on Windows, and a checkout of the repository on Windows for
  the tester scripts.
- Windows reaches the container through WSL2 localhost forwarding, which
  covers TCP only. Run the UDP check with setup A.

**C: Native Linux PC**

- Docker Engine and Python 3 (3.7+).

### 1. Start Server

Same in every setup. In the WSL2 or Linux shell, build the image and start the
container:

```bash
docker build -t doip-uds-server:m10 .
docker run -d --name doip-uds -p 127.0.0.1:13400:13400/tcp -p 127.0.0.1:13400:13400/udp doip-uds-server:m10
docker logs doip-uds
```

### 2. Python Tester

Wait until the log shows `Listening for DoIP`. Both scripts connect to
`127.0.0.1`, so run them where that address reaches the published port.

- **Setups A and C**, in the same WSL2 or Linux shell:

  ```bash
  python3 tools/doip_tester.py demo --port 13400
  python3 tests/integration/test_doip_udp_smoke.py --port 13400
  ```

- **Setup B**, in Windows PowerShell:

  ```powershell
  python .\tools\doip_tester.py demo --port 13400
  ```

The TCP demo should report successful routing activation and print the ECU's
VIN. The UDP check verifies unicast discovery, not LAN broadcasts.

### 3. Clean up

Same in every setup. In the WSL2 or Linux shell from step 1:

```bash
docker stop doip-uds
docker rm doip-uds
```

See the [full Docker demo](docs/m10/demo_m10_3_docker.md) for expected
output, networking, and troubleshooting.

## License

This project is licensed under the [MIT License](LICENSE).
