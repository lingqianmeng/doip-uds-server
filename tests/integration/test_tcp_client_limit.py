#!/usr/bin/env python3
"""Verify that doip_server caps concurrent TCP clients and recovers when slots free."""

import argparse
import queue
import re
import socket
import struct
import subprocess
import sys
import threading
import time

MAX_TCP_CLIENTS = 32
LISTENING_PATTERN = re.compile(
    r"Listening for DoIP vehicle-identification requests on UDP port "
    r"(\d+) and TCP connections on port (\d+)"
)


def read_output(stream, lines):
    for line in stream:
        lines.put(line)
    lines.put(None)


def build_doip_frame(payload_type, payload):
    return struct.pack(">BBHI", 0x02, 0xFD, payload_type, len(payload)) + payload


def expect_closed_by_server(sock, timeout=2.0):
    sock.settimeout(timeout)
    try:
        data = sock.recv(1)
        return data == b""
    except (ConnectionResetError, BrokenPipeError):
        return True
    except socket.timeout:
        return False


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--server", required=True)
    parser.add_argument("--config", required=True)
    args = parser.parse_args()

    process = subprocess.Popen(
        [
            args.server,
            "--config",
            args.config,
            "--bind-address",
            "127.0.0.1",
            "--tcp-port",
            "0",
            "--udp-port",
            "0",
        ],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        bufsize=1,
    )
    output = []
    output_queue = queue.Queue()
    reader = threading.Thread(
        target=read_output, args=(process.stdout, output_queue), daemon=True
    )
    reader.start()

    sockets = []
    extra_sockets = []
    try:
        tcp_port = None
        deadline = time.monotonic() + 10.0
        while time.monotonic() < deadline:
            if process.poll() is not None:
                break
            try:
                line = output_queue.get(timeout=0.1)
            except queue.Empty:
                continue
            if line is None:
                break
            output.append(line)
            match = LISTENING_PATTERN.search(line)
            if match:
                tcp_port = int(match.group(2))
                break
        if tcp_port is None:
            raise RuntimeError("Server did not start listening:\n" + "".join(output))

        for _ in range(MAX_TCP_CLIENTS):
            sockets.append(socket.create_connection(("127.0.0.1", tcp_port), timeout=2.0))

        # Wait until the server has accepted all MAX_TCP_CLIENTS connections.
        accept_deadline = time.monotonic() + 5.0
        accepted_count = 0
        while accepted_count < MAX_TCP_CLIENTS and time.monotonic() < accept_deadline:
            try:
                line = output_queue.get(timeout=0.1)
            except queue.Empty:
                continue
            if line is None:
                break
            output.append(line)
            if "[TCP] Accepted client " in line:
                accepted_count += 1
        if accepted_count < MAX_TCP_CLIENTS:
            raise RuntimeError(
                f"Expected {MAX_TCP_CLIENTS} accepted clients, got {accepted_count}:\n"
                + "".join(output)
            )

        # Excess connections must be closed cleanly by the server.
        for _ in range(2):
            extra = socket.create_connection(("127.0.0.1", tcp_port), timeout=2.0)
            extra_sockets.append(extra)
            if not expect_closed_by_server(extra):
                raise RuntimeError("Excess TCP client was not closed by server")

        # Existing client still responds promptly (no 100 ms stall).
        sockets[0].settimeout(2.0)
        routing_req = build_doip_frame(0x0005, bytes([0x0E, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00]))
        sockets[0].sendall(routing_req)
        response = sockets[0].recv(64)
        if len(response) < 8 or struct.unpack(">H", response[2:4])[0] != 0x0006:
            raise RuntimeError(f"Unexpected routing activation response: {response!r}")

        # Closing one client frees a slot for a new connection.
        sockets.pop().close()
        disconnect_deadline = time.monotonic() + 2.0
        disconnected = False
        while time.monotonic() < disconnect_deadline:
            try:
                line = output_queue.get(timeout=0.1)
            except queue.Empty:
                continue
            if line is None:
                break
            output.append(line)
            if " disconnected" in line:
                disconnected = True
                break
        if not disconnected:
            raise RuntimeError("Server did not observe client disconnect:\n" + "".join(output))

        replacement = socket.create_connection(("127.0.0.1", tcp_port), timeout=2.0)
        sockets.append(replacement)
        replacement.settimeout(2.0)
        replacement_req = build_doip_frame(
            0x0005, bytes([0x0E, 0x81, 0x00, 0x00, 0x00, 0x00, 0x00])
        )
        replacement.sendall(replacement_req)
        replacement_resp = replacement.recv(64)
        if len(replacement_resp) < 8 or struct.unpack(">H", replacement_resp[2:4])[0] != 0x0006:
            raise RuntimeError(
                f"Replacement client did not receive routing response: {replacement_resp!r}"
            )

        print("TCP client cap enforced and slot recovery verified.")
        return 0
    except Exception as error:
        print(error, file=sys.stderr)
        return 1
    finally:
        for sock in sockets + extra_sockets:
            try:
                sock.close()
            except OSError:
                pass
        if process.poll() is None:
            process.terminate()
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
        reader.join(timeout=1)


if __name__ == "__main__":
    raise SystemExit(main())
