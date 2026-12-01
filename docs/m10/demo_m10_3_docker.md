# demo_m10_3_docker

This demo builds and runs the DoIP/UDS simulator as a non-root Docker
container, exercises TCP diagnostics and UDP vehicle identification, and
checks graceful shutdown. It uses the default configuration. The PowerShell
commands publish port 13400 on loopback. The Linux commands publish it on the
default bridge network. Linux (native or WSL2 on Windows) and Docker Engine
are already installed, and `docker run hello-world` succeeds. To keep the
packets from that run, follow [Packet capture](#packet-capture) and start it
before `docker run`. Do not expose this simulator to a real vehicle network.

## Prerequisites

- Docker Engine or Docker Desktop with Linux containers.
  `docker run hello-world` already succeeds.
- CMake is not required on the host. The image build installs its build
  dependencies and runs the CMake/CTest suite in the builder stage. If CTest
  fails, that step fails and the runtime image is not produced.
- Run the commands from the repository root.

## Packet capture

This capture has to be running before the `docker run` in
[Build and run](#build-and-run). Build the image before starting `dumpcap`.
Leave the capture running through the TCP demo and the UDP check, and stop it
before [Verify graceful shutdown](#verify-graceful-shutdown). The trace is a
local `.pcapng` under `captures/`. Files matching `captures/*.pcapng` are
gitignored.

Take the capture on the Linux host that runs Docker Engine, with `dumpcap`
on the `any` interface. For Docker Engine installed in WSL2 Ubuntu, that host
is the WSL2 shell, and `sudo` there is enough to capture. The same command
covers a native Linux machine. `any` is the capture that holds the whole
run-down: the startup announcements on the Docker bridge, the tester's
traffic to `127.0.0.1:13400` on loopback, and the packets `docker-proxy`
forwards into the container.

Confirm this shell is that host. The default bridge is `docker0`:

```sh
ip -br addr show docker0
```

The address is usually `172.17.0.1/16`. Announcements are in this capture only
in the shell where that command prints the bridge. No output means the
default bridge is not here yet: the daemon has not created it, or Docker
Desktop is keeping it in its utility VM.

On that bridge, each `[VAM startup] Sent` line is one UDP datagram from the
container's address to `255.255.255.255:13400`. The datagram stays on the
bridge segment. This is the interface that has the three announcements.
Windows and a LAN peer are outside that segment. The bridge also carries the
TCP diagnostic session and the unicast UDP check after Docker's default
userland proxy, `docker-proxy`, forwards them. Those forwarded packets use
the bridge gateway, usually `172.17.0.1`, and the container address.

Loopback on the same host shows the tester side of a client that uses
`127.0.0.1:13400`. The DoIP bytes there are the bytes the tester sent and
received. With the engine in WSL2, a TCP tester started from Windows
PowerShell arrives through WSL2's localhost forwarder. In the WSL file that
session is `127.0.0.1` on loopback. The bridge then shows a second TCP
connection, from `docker-proxy` to the container, carrying the same DoIP
payload. An `any` capture contains both conversations. A client started in
the Linux shell, including the UDP check, is already on that shell's
loopback, and the same proxy split follows.

Capturing `docker0` alone is the alternative when one container-side trace
is easier to read. Those frames are Ethernet. The file still has the
announcements and the proxied TCP and UDP. The tester's original
`127.0.0.1` socket is the part only `any` adds. If the bridge is not named
`docker0`, use the name from `dumpcap -D`.

Windows Wireshark can record its Npcap Loopback adapter after Npcap is
installed, and that install needs a Windows administrator. The adapter shows
the Windows end of localhost. Announcements that stay on the Docker bridge
are visible on the Linux bridge interface.

A helper container started with `--network container:doip-uds` sees the
server's own interface, the same packets as `docker0`. It can start only
after `docker run` has created the server. The three announcements finish
within about 1.5 seconds, so that sidecar misses the start of the run.

A log line `[VAM startup] Warning: announcement N/3 failed: sendto:
Operation not permitted` means that attempt transmitted nothing. The capture
has no datagram for it. On WSL2 this is the usual result of `--network host`,
described in [Networking](#networking). For the bridge `docker run` in this
demo, a `Sent` line is a datagram on `docker0`.

`dumpcap` is in the `tshark` package. The install uses `sudo` inside WSL or
Linux. If apt asks whether non-superusers may capture packets, either answer
works with the commands below.

```sh
sudo apt-get update
sudo apt-get install -y tshark
```

From the repository root, start the capture and leave it in the foreground.
The filename is UTC. `dumpcap` prints the path when it starts.

```sh
mkdir -p captures
capture="captures/doip_m10_3_$(date -u +%Y%m%dT%H%M%SZ).pcapng"
printf '%s\n' "$capture"
sudo dumpcap -i any -f "port 13400" -w "$capture"
```

The `-f` filter chooses what is written: TCP and UDP on the published host
port, including broadcasts to UDP port 13400. Display filters come later and
can be changed without capturing again. For the troubleshooting publish on
host port 18400, use `-f "port 18400"`. Announcements stay on the bridge when
the port is published on `127.0.0.1` only, as in the PowerShell `docker run`
and the README quick start. A client of `127.0.0.1` still appears on loopback
and, after `docker-proxy`, on the bridge.

For the bridge alone, set `capture` with the block above and run this instead
of `-i any`, after `ip link show docker0` succeeds:

```sh
sudo dumpcap -i docker0 -f "port 13400" -w "$capture"
```

While `dumpcap` is running, use other terminals in this order:

1. `docker run` from [Build and run](#build-and-run).
2. Wait until `docker logs doip-uds` shows three `[VAM startup]` lines. The
   first wait is up to 500 ms, so allow about two seconds. See
   [Check the container](#check-the-container).
3. Run the TCP demo in
   [Exercise TCP diagnostics and UDP discovery](#exercise-tcp-diagnostics-and-udp-discovery).
   From WSL2, the Linux command and the Windows PowerShell command both reach
   the published TCP port.
4. Run the UDP check from the Linux or WSL2 shell in that section. On WSL2,
   that shell is where the unicast request and response are on an interface
   this capture records. The
   [README quick start](../../README.md#quick-start-docker-demo) treats
   Windows-to-WSL2 localhost forwarding as TCP.
5. Pause briefly so the TCP teardown is in the file.

In the `dumpcap` terminal, stop it with **Ctrl+C**. `$capture` is still set
in that shell. Return the file to your user:

```sh
sudo chown "$(id -u):$(id -g)" "$capture"
```

`docker stop` can follow. The shutdown does not have to be in the file.

An `any` capture uses a Linux cooked-capture header. Wireshark still decodes
DoIP on port 13400. The header's interface index matches `ip link` and
separates `lo` from `docker0`.

Open the file from the Linux or WSL2 shell:

```sh
wireshark "$capture"
```

The GUI is the optional `wireshark` package
(`sudo apt-get install -y wireshark`). On WSL2 it opens when WSLg is
available. If Wireshark is already installed on Windows, open the same
`.pcapng` from the `\\wsl$\` copy of `captures/`. Opening a saved file uses
Wireshark's file reader. Npcap is for a live Windows capture. Without a GUI,
print the DoIP frames with `tshark`:

```sh
tshark -r "$capture" -Y "doip"
```

Display filters, in the Wireshark display-filter bar or as the `-Y` argument:

| Filter | What it shows |
|---|---|
| `doip` | Packets Wireshark decodes as DoIP on port 13400. |
| `udp.port == 13400` | Startup announcements and the unicast identification exchange. |
| `tcp.port == 13400` | The diagnostic TCP session, including its handshake and teardown. |
| `uds` | UDS carried inside a decoded diagnostic message. |
| `doip.payload.type == 0x0001` | Vehicle-identification requests. |
| `doip.payload.type == 0x0004` | Announcements and identification responses. |

TCP segment boundaries are not DoIP frame boundaries. Use **Follow → TCP
Stream** on one conversation. On an `any` capture, each unicast exchange is
stored twice. The `127.0.0.1` conversation is the tester side. The
bridge-gateway conversation is `docker-proxy` talking to the container.
Announcements appear on the bridge.

| Exchange | Transport and payload type | What to expect |
|---|---|---|
| Startup announcement | UDP `0x0004` | Three datagrams to `255.255.255.255:13400` when the log says `Sent`. A failed send has no packet. |
| Vehicle-identification request | UDP `0x0001` | The 8-byte request from `test_doip_udp_smoke.py`. |
| Vehicle-identification response | UDP `0x0004` | The 41-byte unicast reply. With the default config the VIN is `WVWZZZ00000000001`. |
| Routing activation request | TCP `0x0005` | Tester `0x0E00`, default activation type. |
| Routing activation response | TCP `0x0006` | ECU `0x1001`, response code `0x10`. |
| Diagnostic message | TCP `0x8001` | Each UDS request and each UDS response in the TCP demo. |
| Diagnostic message ACK | TCP `0x8002` | Code `0x00`, ahead of each UDS response. |

## Build and run

The `Dockerfile` is a multi-stage build. The `build` stage compiles a Release
binary with `-DDOIP_BUILD_TESTS=ON` and runs
`ctest --test-dir /build --output-on-failure`. The `runtime` stage copies
`doip_server` and `config/ecu_config.json` into a Debian Bookworm slim image,
switches to user `65532:65532`, and starts the server with
`--config /etc/doip-uds-server/ecu_config.json`. The entrypoint is
`/usr/local/bin/doip_server`. Arguments after the image name replace that
command.

```powershell
docker build -t doip-uds-server:m10 .
docker run --detach --name doip-uds `
  --publish 127.0.0.1:13400:13400/tcp `
  --publish 127.0.0.1:13400:13400/udp `
  doip-uds-server:m10
```

On Linux, the same image can listen on the default bridge network. `-d` runs
it in the background, and `-p` publishes container port 13400 for TCP and UDP
on the host. Start [Packet capture](#packet-capture) before this command so
the file includes startup. Remove an existing `doip-uds` container first; see
[Container lifecycle](#container-lifecycle).

```sh
docker run -d --name doip-uds -p 13400:13400/tcp -p 13400:13400/udp doip-uds-server:m10
```

To rebuild from an empty cache, remove the container and the image first.
`docker rmi` fails while a container still references the image, with
`conflict: unable to delete doip-uds-server:m10`. `docker builder prune -f`
is optional: it deletes unused build cache and leaves the tagged image in
place until `docker rmi`.

```sh
docker rm -f doip-uds
docker rmi doip-uds-server:m10
docker builder prune -f
docker build --no-cache -t doip-uds-server:m10 .
```

A later source change is picked up by a normal
`docker build -t doip-uds-server:m10 .`, because the image copies the build
context. Create a new container to run that image. `docker start` runs the
image recorded on the existing container. `.dockerignore` excludes `docs/`,
so a documentation-only edit does not change the image.

Confirm the container runs as a non-root user and that it is listening:

```powershell
docker inspect --format '{{.Config.User}}' doip-uds
docker logs doip-uds
```

The reported user is `65532:65532`. The startup log lists the TCP and UDP
ports. The image includes `/etc/doip-uds-server/ecu_config.json`; the server
receives that explicit path as its startup configuration.

## Check the container

`docker run -d` prints a container id and returns. The server log is the
`docker logs` output from the previous section. The first announcement waits
up to 500 ms, and the next two follow at 500 ms intervals, so the three
`[VAM startup] Sent` lines can take up to about 1.5 seconds.

```sh
docker ps
docker port doip-uds
```

`docker ps` lists `doip-uds` and image `doip-uds-server:m10`. For the bridge
publish above, `docker port` prints:

```text
13400/tcp -> 0.0.0.0:13400
13400/tcp -> [::]:13400
13400/udp -> 0.0.0.0:13400
13400/udp -> [::]:13400
```

A daemon without IPv6 prints the `0.0.0.0` lines only. The loopback publish
binds host port 13400 on `127.0.0.1` instead. With the default configuration,
the log shows:

```text
doip_server 0.1.0 loaded ECU identity at logical address 0x1001
[UDS] Configured synthetic DTCs: DTC_RAM_TEST DTC_RAM_ECC DTC_CONTROL_MODULE DTC_ROM_CHECK DTC_MEMORY_PROTECTION DTC_CONTROLLER_SUPERVISION DTC_NVM_OPERATION DTC_ADC_CHECK DTC_POWER_MONITORING DTC_SBC_CHECK
Listening for DoIP vehicle-identification requests on UDP port 13400 and TCP connections on port 13400. Press Ctrl+C to stop.
[VAM startup] Sent 1/3 to 255.255.255.255:13400 VIN=WVWZZZ00000000001
[VAM startup] Sent 2/3 to 255.255.255.255:13400 VIN=WVWZZZ00000000001
[VAM startup] Sent 3/3 to 255.255.255.255:13400 VIN=WVWZZZ00000000001
```

The listening line is the server's normal text. With `-d`, stop the container
with `docker stop`, which sends `SIGTERM`. Each `Sent` line means that
announcement's `sendto` to `255.255.255.255:13400` succeeded on the container
network. Those datagrams are on the Docker bridge, and
[Packet capture](#packet-capture) records them there.
[Networking](#networking) covers a refused send, which transmits nothing, and
why another machine does not receive the broadcast.

## Exercise TCP diagnostics and UDP discovery

`tools/doip_tester.py` always connects to `127.0.0.1`. `--port` selects the
local TCP port; `13400` is also the default. Run the tester against the
forwarded TCP port.

On Linux:

```sh
python3 tools/doip_tester.py demo --port 13400
```

On Windows PowerShell, from the repository root:

```powershell
python .\tools\doip_tester.py demo --port 13400
```

On WSL2, that PowerShell command reaches the published port because WSL2
forwards localhost TCP into the Linux VM.

A successful demo prints:

```text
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

Routing activation uses tester address `0x0E00` and ECU address `0x1001`.
The VIN and the initial DID `F1A0` value `00 00 00 00` come from
`config/ecu_config.json`. A write in the default session is rejected with
NRC `7F 2E 7E`. After extended session, the same write is rejected with
`7F 2E 33` until SecurityAccess completes. On a new connection the
AirbagDeployment seed response is `67 5F 00 00 12 34`, and the simulator
demonstration key response is `67 60`. DID `F1A0` then reads back
`11 22 33 44`. A write to the read-only VIN is rejected with `7F 2E 31`.
The default configuration has ten synthetic DTCs, and the demo reports
`Configured DTC count: 10`.

The seed and key are simulator demonstration data for this fixed TCP
exchange. After the demo, `docker logs doip-uds` also contains `[TCP]` and
`[UDS]` lines for that connection. A failed run prints
`DoIP tester failed: ...` to standard error and exits `1`.

Send a unicast UDP vehicle-identification request through the published UDP
port. From Linux or WSL2:

```sh
python3 tests/integration/test_doip_udp_smoke.py --port 13400
```

From Windows PowerShell:

```powershell
python .\tests\integration\test_doip_udp_smoke.py --port 13400
```

Port publishing forwards this unicast request and the reply. For Docker
Engine inside WSL2, run the Linux command. The
[README quick start](../../README.md#quick-start-docker-demo) records that
Windows-to-WSL2 localhost forwarding carries TCP, so the UDP check belongs
in the WSL shell. That is also where [Packet capture](#packet-capture)
records the exchange. Broadcast limits are in [Networking](#networking).

To supply a different ECU configuration, mount a readable JSON file at the
container path and recreate the container:

```powershell
docker run --detach --name doip-uds-custom `
  --publish 127.0.0.1:13400:13400/tcp `
  --publish 127.0.0.1:13400:13400/udp `
  --mount "type=bind,source=$((Resolve-Path .\config\ecu_config.json).Path),target=/etc/doip-uds-server/ecu_config.json,readonly" `
  doip-uds-server:m10
```

On Linux, add
`-v "$(pwd)/config/ecu_config.json:/etc/doip-uds-server/ecu_config.json:ro"`
to the bridge `docker run` in [Build and run](#build-and-run). To mount the
file at a different container path, pass `--config` so it replaces the
default command:

```sh
docker run -d --name doip-uds \
  -p 13400:13400/tcp \
  -p 13400:13400/udp \
  -v "$(pwd)/config/ecu_config.json:/config/ecu_config.json:ro" \
  doip-uds-server:m10 \
  --config /config/ecu_config.json
```

The mounted configuration must be readable by user `65532`. The tester
command in this demo expects logical address `0x1001`, which is the address
in `config/ecu_config.json`. Configuration changes require recreating or
restarting the container. Runtime DID writes and DTC clears are in-memory
simulator state and are not persisted.

## Verify graceful shutdown

```powershell
docker stop --time 5 doip-uds
docker logs doip-uds
docker inspect --format '{{.State.ExitCode}}' doip-uds
docker rm doip-uds
```

The logs should include `DoIP server stopped.` and the container exit code
should be `0`. The existing CTest suite also includes a Linux `SIGTERM`
shutdown check. Docker smoke tests run in the GitHub Actions CI workflow.

## Container lifecycle

`docker stop` sends `SIGTERM`. The image sets `STOPSIGNAL SIGTERM`, and the
server handles `SIGTERM` and `SIGINT` with the same shutdown. A clean
shutdown adds a blank line and then:

```text
DoIP server stopped.
```

The container exit code is `0`. That line is the orderly shutdown. A fatal
server error prints `DoIP server failed: ...` and the process exits `1`.

`docker ps` lists running containers. After a stop, `docker ps -a` shows
`doip-uds` as `Exited (0)`.

`docker start doip-uds` starts that same container. The process loads the
configuration again and sends three new announcements. In-memory DID and DTC
changes from the previous process are gone.

`docker run` creates a new container. When `doip-uds` already exists,
including while it is stopped, Docker rejects the name:

```text
docker: Error response from daemon: Conflict. The container name "/doip-uds" is already in use by container "<id>". You have to remove (or rename) that container to be able to reuse that name.
```

Start the existing container with `docker start doip-uds`, or remove it with
`docker rm -f doip-uds` and run the command from
[Build and run](#build-and-run) again.

## Networking

With `-p`, TCP to `127.0.0.1:13400` on the Docker host reaches the server.
That is the address the Python tester uses. On WSL2, Windows PowerShell can
use the same port because WSL2 forwards localhost TCP into the Linux VM.

Publishing `13400/udp` does not carry broadcast discovery from Windows into
WSL2 or into the bridge network. A Windows datagram to
`255.255.255.255:13400` does not arrive as a vehicle-identification request
inside the container. Startup announcements are sent to that same limited
broadcast address on the container network. A host capture of the ones that
were sent is described in [Packet capture](#packet-capture). TCP to a known
host IP still reaches the published port. Docker Desktop networking differs
from native Linux Docker; record actual results for a separate LAN peer.

`--network host` places the server in the host network namespace, where it
binds port 13400 on the host directly. On WSL2, `sendto` of
`255.255.255.255` can fail with `sendto: Operation not permitted`. Since
PR #43 (issue #42), each failed announcement is only a warning, and the
server keeps running:

```text
[VAM startup] Warning: announcement 1/3 failed: sendto: Operation not permitted
[VAM startup] Warning: announcement 2/3 failed: sendto: Operation not permitted
[VAM startup] Warning: announcement 3/3 failed: sendto: Operation not permitted
```

The server still waits 500 ms between those attempts. TCP diagnostics and
UDP identification requests continue. A refused identification response is
logged as `[VAM response] Warning: response to <address>:<port> failed: ...`
and the receive loop continues. An error that means the UDP socket itself is
unusable still stops the process with `DoIP server failed: ...`. On native
Linux, host networking can send the announcements and log `Sent` instead.
Failure to bind a port, or to load the configuration, is still fatal. Log
lines are flushed, so `docker logs` shows `[TCP]`, `[UDS]`, and `[VAM]`
output without allocating a TTY.

## Troubleshooting

When the tester prints `DoIP tester failed: Could not connect to the local
DoIP server on TCP port 13400:` (on Linux, often `Connection refused`) or
`DoIP tester failed: Timed out while waiting for a DoIP frame`, check the
container and its log:

```sh
docker ps -a
docker logs doip-uds
```

`docker ps` omits exited containers. `docker ps -a` includes them. A fatal
error after startup begins is `DoIP server failed: ...`. If port 13400 is
already taken in the container's network namespace, the log is:

```text
DoIP server failed: bind: Address already in use
```

The container exits `1` and never prints `Listening for DoIP`. A missing or
unreadable configuration fails earlier, still with exit code `1`:

```text
Failed to load ECU identity: Unable to open ECU configuration file '<path>'
```

If `docker run` reports `Bind for 0.0.0.0:13400 failed: port is already
allocated`, host port 13400 is already published. Stop the other publisher
and remove any container left in the `Created` state (`docker ps -a`, then
`docker rm -f`). To leave the other publisher running, map a free host port
and pass that port to the tester. The process inside the container still
listens on 13400:

```sh
docker run -d --name doip-uds -p 18400:13400/tcp -p 18400:13400/udp doip-uds-server:m10
python3 tools/doip_tester.py demo --port 18400
```

After a source change, run `docker build -t doip-uds-server:m10 .` again,
then `docker rm -f doip-uds` and the `docker run` command in
[Build and run](#build-and-run). `docker start` keeps the image the current
container was created from. Use the `--no-cache` sequence in that section
when cached layers should be discarded.

## CI build note

The Debian Bookworm builder uses GCC 12 with optimized builds and warnings
treated as errors. GCC diagnosed some valid `std::vector::insert` patterns in
test-only DoIP message helpers as bounds warnings inside libstdc++; those
helpers now allocate the final message size and copy into place. The resolved
incident and CI verification are recorded in the
[M10 plan](m10_container_security_plan.md#m103-ci-build-issue-gcc-12-vector-warnings).

## Command reference

| Command | Purpose |
|---|---|
| `docker build -t doip-uds-server:m10 .` | Build the image. CTest in the build stage fails the build when tests fail. |
| `docker build --no-cache -t doip-uds-server:m10 .` | Rebuild without using the build cache. |
| `docker rm -f doip-uds` | Remove the container if it is running or stopped. |
| `docker rmi doip-uds-server:m10` | Remove the image after no container references it. |
| `docker builder prune -f` | Delete unused build cache without prompting. |
| `docker run -d --name doip-uds -p 13400:13400/tcp -p 13400:13400/udp doip-uds-server:m10` | Start on the default bridge and publish port 13400. |
| `ip -br addr show docker0` | Show the default bridge. Capture in the shell where this prints an address. |
| `sudo apt-get install -y tshark` | Install `dumpcap` and `tshark` for the packet capture. |
| `sudo dumpcap -i any -f "port 13400" -w captures/doip_m10_3_<timestamp>.pcapng` | Record port 13400 on every interface. Start before `docker run`, then stop with Ctrl+C. |
| `sudo dumpcap -i docker0 -f "port 13400" -w captures/doip_m10_3_<timestamp>.pcapng` | Record port 13400 on the default bridge only. |
| `tshark -r captures/doip_m10_3_<timestamp>.pcapng -Y doip` | Print DoIP packets from the saved capture. |
| `docker ps` / `docker ps -a` | List running containers, or running and stopped containers. |
| `docker logs doip-uds` | Show the server log. |
| `docker port doip-uds` | Show published TCP and UDP port 13400. |
| `python3 tools/doip_tester.py demo --port 13400` | Run the demo from Linux against `127.0.0.1`. |
| `python .\tools\doip_tester.py demo --port 13400` | Run the same demo from Windows PowerShell. |
| `python3 tests/integration/test_doip_udp_smoke.py --port 13400` | Unicast UDP identification check from Linux or WSL2. |
| `python .\tests\integration\test_doip_udp_smoke.py --port 13400` | The same UDP check from Windows PowerShell. |
| `docker stop --time 5 doip-uds` | Send `SIGTERM` and wait up to 5 seconds. |
| `docker start doip-uds` | Start the existing container again. |
