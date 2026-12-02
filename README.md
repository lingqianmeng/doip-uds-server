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

Run this from a Linux shell, either native Linux or Ubuntu on WSL2. Docker
Engine is in that same shell. The server and the tester are two containers
on the user-defined network `doipnet`. No separate ECU, Raspberry Pi, or
vehicle is needed, and there is no Windows run step. Do not connect the
simulator to a real vehicle network.

Set `bind_address` to `169.254.1.10` and `broadcast_address` to
`169.254.255.255` in `config/ecu_config.json`. The container `--ip` matches
`bind_address`. The full procedure, including the bridge capture and the
case where `iptables-legacy` drops the new bridge, is in the
[M10.3 Docker demo](docs/m10/demo_m10_3_docker.md).

```bash
docker build -t doip-uds-server:m10 .
docker network create --subnet 169.254.0.0/16 --gateway 169.254.0.1 doipnet
docker run -d --name doip-uds \
  --network doipnet --ip 169.254.1.10 \
  -v "$PWD/config/ecu_config.json:/etc/doip-uds-server/ecu_config.json:ro" \
  doip-uds-server:m10
docker run --rm --network doipnet --ip 169.254.1.20 \
  -v "$PWD":/w python:3 \
  python /w/tools/doip_tester.py demo --discover --broadcast 169.254.255.255
docker stop doip-uds
docker rm doip-uds
docker network rm doipnet
```

The tester prints `Discovered ECU at 169.254.1.10:13400` and then the TCP
demo, including the VIN and `Configured DTC count: 10`.

See the [full Docker demo](docs/m10/demo_m10_3_docker.md) for expected
output, networking, and troubleshooting.

## License

This project is licensed under the [MIT License](LICENSE).
