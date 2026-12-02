# demo_m10_3_docker

This is the M10 container setup. Run it from a Linux shell: native Linux, or
Ubuntu inside WSL2. The server and the tester are two containers on one
user-defined Docker network. The server's IP and announcement destination
come from `config/ecu_config.json`. The tester learns that IP from the UDP
source address of the vehicle announcement, then opens TCP to it.

Do not connect this simulator to a real vehicle network. There is no Windows
run step. A saved capture can be opened in Wireshark on Windows; that is only
a way to view the file.

## Prerequisites

- Docker Engine in the same Linux environment as the shell.
  `docker run hello-world` already succeeds. The bridge interface created
  below must show up in this shell (`ip link`). Docker Desktop's utility VM
  keeps that bridge somewhere else, so this procedure uses the engine in the
  shell.
- `sudo` in that shell, for `dumpcap`. **Packet capture** has the first-time
  install (`tshark`, or `tcpdump` when that package cannot be installed), how
  to stop the monitor, and how to open the saved file.
- Run the commands from the repository root.
- The image build needs network access. CMake is not required on the host.

## Network settings

ISO 13400 puts no IP address in the vehicle-announcement payload. The payload
carries the VIN, logical address, EID, and GID. The tester records the IP
from the UDP source address of the announcement.

`bind_address` and `broadcast_address` in `config/ecu_config.json` are
optional. When they are omitted, the server binds `0.0.0.0` and announces to
`255.255.255.255`. For this exercise set them to the subnet used below:

```json
"bind_address": "169.254.1.10",
"broadcast_address": "169.254.255.255"
```

`bind_address` is the server's IP. TCP listens on it. UDP listens on
`0.0.0.0`, because Linux delivers a subnet broadcast to the wildcard socket
and not to a socket bound only to the unicast address. The kernel chooses
the UDP source from the address on that interface, so `--ip` has to equal
`bind_address`. The server does not write the configured address into the
packet header. `broadcast_address` is the destination of the three startup
announcements.
`--bind-address` on the command line overrides the configured bind address.
The container is started with `--ip` equal to `bind_address`.

The copy of the file in the repository keeps the open defaults so a machine
without `169.254.1.10` can still start. Change the two values, then mount
the file into the container as shown below. The file must stay readable by
user `65532`.

## Build

The `Dockerfile` is a multi-stage build. The build stage compiles a Release
binary, runs CTest, and the runtime stage copies `doip_server` and
`config/ecu_config.json` into a Debian Bookworm slim image. The process runs
as `65532:65532` and loads
`--config /etc/doip-uds-server/ecu_config.json`.

```sh
docker build -t doip-uds-server:m10 .
```

A later source change needs another `docker build -t doip-uds-server:m10 .`
and a new container. `docker start` keeps the image the current container
was created from. `.dockerignore` excludes `docs/`, so a documentation-only
edit does not change the image.

## Create the network

```sh
docker network create --subnet 169.254.0.0/16 --gateway 169.254.0.1 doipnet
iface=$(docker network inspect -f '{{printf "br-%.12s" .Id}}' doipnet)
ip -br addr show "$iface"
```

The address on `$iface` is `169.254.0.1/16`. Docker Engine 29 accepts the
link-local pool `169.254.0.0/16`. If `docker network create` rejects that
pool, use `192.168.100.0/24` with gateway `192.168.100.1`, set
`bind_address` to `192.168.100.10` and `broadcast_address` to
`192.168.100.255`, and use those addresses in the commands below.

On Ubuntu 24.04's `docker.io` 29, `iptables` (nft) accepts the new bridge
and `iptables-legacy` can still drop forwarded frames. The legacy FORWARD
policy is DROP, and its allow rule lists `docker0` only. Without the rule
below, a capture on `$iface` shows the tester's request and the server never
logs a response. Add the allow when that legacy chain exists:

```sh
if sudo iptables-legacy -S DOCKER-FORWARD >/dev/null 2>&1; then
  sudo iptables-legacy -C DOCKER-FORWARD -i "$iface" -j ACCEPT 2>/dev/null \
    || sudo iptables-legacy -A DOCKER-FORWARD -i "$iface" -j ACCEPT
fi
```

## Packet capture

The monitor is `dumpcap`. It writes the capture file. `tshark` and Wireshark
only read that file. Wireshark does not need to be running during the demo.
Opening a saved file on Windows does not need Npcap.

Run the demo in this order. The capture cannot start before the network
exists.

1. Create `doipnet` and set `$iface` (**Create the network**), in the same
   shell that will run the monitor. Docker creates the bridge (`br-…`) only
   when that network exists.
2. Start the monitor on `$iface` (**Start the monitor** below).
3. Start the server container (**Start the server**), in another terminal.
4. Start the tester (**Discover, then open TCP**).

`$iface` can be DOWN until a container attaches; `dumpcap` still records the
announcements. Leave the monitor terminal running through steps 3 and 4.
Stop the monitor and read the file after the tester exits. If `$iface` is
empty in this shell, `dumpcap` prints `There is no interface with that
adapter index`. Set `$iface` again from **Create the network** before
starting the monitor. The steps are below.

### Install on WSL or Ubuntu

Install this once on the Ubuntu system that runs the shell, including Ubuntu
on WSL2. The Ubuntu/Debian package `tshark` provides both `dumpcap` (writes
the capture) and `tshark` (reads it). `sudo: dumpcap: command not found`
means that package is not installed yet.

```sh
sudo apt-get update && sudo apt-get install -y tshark
```

If apt asks whether non-superusers should be able to capture packets, answer
**No**. That is the default. The demo runs `dumpcap` and `tcpdump` with
`sudo`, so the capture works either way. **Yes** would let the normal Ubuntu
user capture without `sudo`. Debian leaves that disabled by default because
it lets that account see network traffic. **No** is the better fit on a work
PC.

`tcpdump` is the alternative when `tshark` cannot be installed. Install the
`tcpdump` package (`sudo apt-get install -y tcpdump`) and use its command
below. `tcpdump` writes the file. Wireshark, or a later `tshark` install,
reads it.

A GUI is optional. Install the separate `wireshark` package to open the file
in a window. On WSL2 that window needs WSLg. The demo does not need it.

### Start the monitor

```sh
mkdir -p captures
capture="captures/doip_m10_3_$(date -u +%Y%m%dT%H%M%SZ).pcapng"
touch "$capture"
sudo dumpcap -i "$iface" -w "$capture"
```

Leave this terminal running. `captures/*.pcapng` is gitignored. The filename
is UTC.

`tcpdump` writes a classic pcap instead of pcapng. Wireshark opens either:

```sh
sudo tcpdump -i "$iface" -n -U -w captures/doip_m10_3.pcap udp port 13400
```

### Stop the monitor

After the tester in **Discover, then open TCP** exits, wait a moment so the
TCP teardown is in the file. Press **Ctrl+C** in the monitor terminal. That
terminal is the `dumpcap` shell, or the `tcpdump` shell when `tcpdump` is the
monitor.

`sudo` can leave the file owned by root. `chown` it so the current user can
open it. `$capture` is still set in the `dumpcap` terminal:

```sh
sudo chown "$(id -u):$(id -g)" "$capture"
```

For the `tcpdump` file, use `captures/doip_m10_3.pcap` in place of `$capture`.

### Read the file on WSL or Ubuntu

`tshark` prints the DoIP frames. In the `dumpcap` terminal, `$capture` is
still set:

```sh
tshark -r "$capture" -Y doip
```

From another shell, pass `captures/doip_m10_3_<timestamp>.pcapng`. For the
`tcpdump` file, pass `captures/doip_m10_3.pcap`.

`wireshark "$capture"` opens a GUI when the `wireshark` package is installed
and a display is available. On WSL2 that display is WSLg. The display filters
and the frames from a checked run are under **Stop the capture and read it**.

### Read the file on Windows

`dumpcap` (or `tcpdump`) has already written the file. Wireshark only reads
it. Install Wireshark on Windows when it is not already installed, then
choose **File → Open** and select the `.pcapng`, or the `.pcap` from
`tcpdump`. Opening a saved file does not need Npcap. Wireshark does not need
to have been running during the demo.

When the repository is on the Windows filesystem, WSL shows that checkout
under `/mnt/c/...`. Open the Windows `captures` folder of the same checkout.
A repository at `C:\Users\...\Projects\doip-uds-server` stores the file in:

```text
C:\Users\...\Projects\doip-uds-server\captures\
```

When the file lives only inside the distro, the repository is not under
`/mnt/c`. Open `\\wsl$\<distro>\` and the path under `captures/`. `<distro>`
is the WSL distribution name, such as `Ubuntu`. This file inside Ubuntu:

```text
/home/<user>/Projects/doip-uds-server/captures/doip_m10_3_<timestamp>.pcapng
```

is this path on Windows:

```text
\\wsl$\Ubuntu\home\<user>\Projects\doip-uds-server\captures\doip_m10_3_<timestamp>.pcapng
```

## Start the server

In another terminal, from the repository root:

```sh
docker rm -f doip-uds
docker run -d --name doip-uds \
  --network doipnet --ip 169.254.1.10 \
  -v "$PWD/config/ecu_config.json:/etc/doip-uds-server/ecu_config.json:ro" \
  doip-uds-server:m10
```

`--ip` matches `bind_address`. Wait until the log shows three `[VAM startup]`
lines. The first wait is up to 500 ms, and the next two follow at 500 ms, so
allow about two seconds.

```sh
docker logs doip-uds
```

With the default identity and the addresses above, the log includes:

```text
doip_server 0.1.0 loaded ECU identity at logical address 0x1001
Listening for DoIP vehicle-identification requests on UDP port 13400 and TCP connections on port 13400. Press Ctrl+C to stop.
ECU network bind 169.254.1.10, announcements to 169.254.255.255:13400.
[VAM startup] Sent 1/3 to 169.254.255.255:13400 VIN=WVWZZZ00000000001
[VAM startup] Sent 2/3 to 169.254.255.255:13400 VIN=WVWZZZ00000000001
[VAM startup] Sent 3/3 to 169.254.255.255:13400 VIN=WVWZZZ00000000001
```

`docker inspect --format '{{.Config.User}}' doip-uds` reports `65532:65532`.

## Discover, then open TCP

`tools/doip_tester.py` connects to `127.0.0.1` unless told otherwise. From
the tester container that address is the tester itself.
`demo --discover` sends a vehicle-identification request to `--broadcast`,
reads the server IP from the UDP source address and the logical address from
the payload, and then runs routing activation and the UDS demo over TCP to
that IP.

```sh
docker run --rm --network doipnet --ip 169.254.1.20 \
  -v "$PWD":/w python:3 \
  python /w/tools/doip_tester.py demo --discover --broadcast 169.254.255.255
```

A successful run prints:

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

`docker logs doip-uds` then also contains `[VAM response] Sent to 169.254.1.20:<port>`
and `[TCP]` lines for `169.254.1.20`. The source port changes each run.

The same container can send a unicast identification request to the server
IP. That check does not use the subnet broadcast:

```sh
docker run --rm --network doipnet --ip 169.254.1.20 \
  -v "$PWD":/w python:3 \
  python /w/tests/integration/test_doip_udp_smoke.py --host 169.254.1.10 --port 13400
```

It prints `UDP vehicle-identification succeeded: VIN WVWZZZ00000000001 from 169.254.1.10:13400`.

`demo --host 169.254.1.10` skips discovery and opens TCP directly. The
default `--host` remains `127.0.0.1`.

## Stop the capture and read it

After the tester exits, stop and open the file as described in **Packet
capture**. Wait a moment so the TCP teardown is in the file, press **Ctrl+C**
in the monitor terminal, and `chown` the file when `sudo` left it owned by
root. On WSL or Ubuntu, with `$capture` still set in the `dumpcap` terminal:

```sh
sudo chown "$(id -u):$(id -g)" "$capture"
tshark -r "$capture" -Y doip
```

For the `tcpdump` file, use `captures/doip_m10_3.pcap` in place of `$capture`.
**Packet capture** has the first-time install and the Windows **File → Open**
paths: the `captures` folder of a `/mnt/c` checkout, or `\\wsl$\<distro>\`
when the file lives only inside the distro.

Display filters:

| Filter | What it shows |
|---|---|
| `doip` | Frames Wireshark decodes as DoIP. |
| `udp.port == 13400` | Announcements, the identification request, and its reply. |
| `ip.dst == 169.254.255.255` | The subnet-broadcast request and the three startup announcements. |
| `ip.src == 169.254.1.10` | Datagrams and TCP segments from the server. |
| `tcp.port == 13400` | Routing activation and the UDS exchange. |
| `eth.dst == ff:ff:ff:ff:ff:ff` | Ethernet broadcasts, including ARP. Combine with `doip` to hide ARP. |
| `uds` | UDS inside a decoded diagnostic message. |

On a checked run the DoIP frames were:

| Exchange | What the capture showed |
|---|---|
| Startup announcement | Three UDP frames, `169.254.1.10` to `169.254.255.255:13400`, payload type `0x0004`, Ethernet destination `ff:ff:ff:ff:ff:ff`. |
| Vehicle-identification request | UDP `169.254.1.20` to `169.254.255.255:13400`, payload type `0x0001`, eight bytes `ff 00 00 01 00 00 00 00`. |
| Vehicle-identification response | UDP `169.254.1.10:13400` to `169.254.1.20`, payload type `0x0004`. The VIN is `WVWZZZ00000000001` and the logical address is `0x1001`. |
| TCP | `169.254.1.20` to `169.254.1.10:13400`. Routing activation request `0x0005`, response `0x0006`, diagnostic messages `0x8001`, and acknowledgements `0x8002`. |

TCP segment boundaries are not DoIP frame boundaries. Use **Follow → TCP
Stream** on the conversation between `169.254.1.20` and `169.254.1.10`. That
is a Wireshark action on the open file. **Packet capture** has the WSL or
Ubuntu GUI command and the Windows **File → Open** paths.

## Shutdown

```sh
docker stop --time 5 doip-uds
docker logs doip-uds
docker inspect --format '{{.State.ExitCode}}' doip-uds
docker rm doip-uds
```

The log ends with `DoIP server stopped.` and the exit code is `0`.
`docker stop` sends `SIGTERM`. After a stop, `docker ps -a` shows
`Exited (0)`. `docker start doip-uds` loads the configuration again and
sends three new announcements. In-memory DID and DTC changes are gone.

`docker run` refuses the name `doip-uds` while that container exists, including
while it is stopped. Remove it with `docker rm -f doip-uds`, or start the
existing one.

To remove the network after the capture has stopped:

```sh
docker network rm doipnet
```

If the legacy allow rule was added, remove it as well:

```sh
sudo iptables-legacy -D DOCKER-FORWARD -i "$iface" -j ACCEPT
```

## Troubleshooting

`DoIP server failed: bind: Cannot assign requested address` means
`bind_address` is not assigned to the container. `--ip` has to be that
address, and it must belong to `doipnet`.

`DoIP discovery failed: timed out` with the request visible in the capture
and no `[VAM response]` line means the bridge did not deliver the frame into
the server. Check the legacy FORWARD rule above.

`Could not connect to the DoIP server at 127.0.0.1:13400` means the tester
was started without `--discover` or `--host`. Inside the tester container,
`127.0.0.1` is not the server.

`DoIP server failed: bind: Address already in use` means port 13400 is taken
in that container's network namespace. A missing configuration prints
`Failed to load ECU identity: Unable to open ECU configuration file` and
exits `1`. The mounted file has to be readable by user `65532`.

After a source change, rebuild the image, remove `doip-uds`, and run the
`docker run` command again.

## CI build note

The Debian Bookworm builder uses GCC 12 with warnings treated as errors.
The resolved GCC 12 vector-warning incident is recorded in the
[M10 plan](m10_container_security_plan.md#m103-ci-build-issue-gcc-12-vector-warnings).
The GitHub smoke test still publishes `127.0.0.1` and runs the tester on the
runner. That is the loopback default, not this two-container setup.

## Command reference

| Command | Purpose |
|---|---|
| `docker build -t doip-uds-server:m10 .` | Build the image. CTest in the build stage fails the build when tests fail. |
| `docker network create --subnet 169.254.0.0/16 --gateway 169.254.0.1 doipnet` | Create the user-defined subnet. |
| `docker network inspect -f '{{printf "br-%.12s" .Id}}' doipnet` | Print the bridge interface name. |
| `sudo dumpcap -i "$iface" -w captures/doip_m10_3_<timestamp>.pcapng` | Record the bridge. Install `tshark` first (**Packet capture**). Start before the server container. After the tester exits, wait a moment, then stop with Ctrl+C. |
| `docker run -d --name doip-uds --network doipnet --ip 169.254.1.10 -v "$PWD/config/ecu_config.json:/etc/doip-uds-server/ecu_config.json:ro" doip-uds-server:m10` | Start the server on the configured IP. |
| `docker run --rm --network doipnet --ip 169.254.1.20 -v "$PWD":/w python:3 python /w/tools/doip_tester.py demo --discover --broadcast 169.254.255.255` | Discover the server, then run the TCP and UDS demo. |
| `docker run --rm --network doipnet --ip 169.254.1.20 -v "$PWD":/w python:3 python /w/tests/integration/test_doip_udp_smoke.py --host 169.254.1.10 --port 13400` | Unicast UDP identification check. |
| `tshark -r captures/doip_m10_3_<timestamp>.pcapng -Y doip` | Print DoIP frames from the capture. Windows **File → Open** is in **Packet capture**. |
| `docker stop --time 5 doip-uds` | Send `SIGTERM` and wait up to 5 seconds. |
| `docker network rm doipnet` | Remove the user-defined network. |
