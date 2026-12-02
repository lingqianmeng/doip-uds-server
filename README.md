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
`bind_address`. The full procedure, including the first-time `tshark`
install, how to stop the capture, how to open the file, and the case where
`iptables-legacy` drops the new bridge, is in the
[M10.3 Docker demo](docs/m10/demo_m10_3_docker.md).

Run it in this order. The capture cannot start before the network exists.

1. Build the server image, create `doipnet`, and set `$iface`.
2. Start `dumpcap` on `$iface`. Leave that terminal running.
3. In another terminal, start the server container.
4. Start the tester.

```bash
docker build -t doip-uds-server:m10 .
docker network create --subnet 169.254.0.0/16 --gateway 169.254.0.1 doipnet
iface=$(docker network inspect -f '{{printf "br-%.12s" .Id}}' doipnet)
echo "$iface"
```

`$iface` must print a bridge name such as `br-0123456789ab`, not an empty
line. Install `tshark` once if `dumpcap` is missing (`sudo apt-get update &&
sudo apt-get install -y tshark`). Then start the capture in this same
terminal:

```bash
mkdir -p captures
capture="captures/doip_m10_3_$(date -u +%Y%m%dT%H%M%SZ).pcapng"
touch "$capture"
sudo dumpcap -i "$iface" -w "$capture"
```

In another terminal, from the repository root, start the server and then the
tester. The tester uses the public `python:3` image, so it has no separate
build step. `--rm` deletes that tester container when the script exits.

```bash
docker run -d --name doip-uds \
  --network doipnet --ip 169.254.1.10 \
  -v "$PWD/config/ecu_config.json:/etc/doip-uds-server/ecu_config.json:ro" \
  doip-uds-server:m10
docker run --rm --network doipnet --ip 169.254.1.20 \
  -v "$PWD":/w python:3 \
  python /w/tools/doip_tester.py demo --discover --broadcast 169.254.255.255
```

After the tester exits, stop the server and remove the network. `dumpcap` is
capturing on `$iface`, the bridge for `doipnet`. Once `docker network rm`
removes that bridge, `dumpcap` exits by itself:

```bash
docker stop doip-uds
docker rm doip-uds
docker network rm doipnet
```

The tester prints `Discovered ECU at 169.254.1.10:13400` and then the TCP
demo, including the VIN and `Configured DTC count: 10`.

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

See the [full Docker demo](docs/m10/demo_m10_3_docker.md) for expected
output, networking, and troubleshooting.

## License

This project is licensed under the [MIT License](LICENSE).
