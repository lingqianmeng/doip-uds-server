#!/usr/bin/env python3
"""Exercise the local Python tester against the built DoIP server."""

import argparse
import importlib.util
import os
import queue
import re
import socket
import subprocess
import sys
import threading
import time
import unittest
from pathlib import Path


REPOSITORY_ROOT = Path(__file__).resolve().parents[2]
TESTER_SCRIPT = REPOSITORY_ROOT / "tools" / "doip_tester.py"
TESTER_MODULE_SPEC = importlib.util.spec_from_file_location(
    "doip_tester", TESTER_SCRIPT
)
doip_tester = importlib.util.module_from_spec(TESTER_MODULE_SPEC)
TESTER_MODULE_SPEC.loader.exec_module(doip_tester)


class DoipTesterIntegration(unittest.TestCase):
    server_path = None
    config_path = None
    server_process = None
    server_output = []
    output_queue = None
    output_reader = None
    tcp_port = None
    udp_port = None

    @classmethod
    def setUpClass(cls):
        command = [
            str(cls.server_path),
            "--config",
            str(cls.config_path),
            "--bind-address",
            "127.0.0.1",
            "--tcp-port",
            "0",
            "--udp-port",
            "0",
        ]
        cls.server_process = subprocess.Popen(
            command,
            cwd=REPOSITORY_ROOT,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            bufsize=1,
        )
        cls.output_queue = queue.Queue()
        cls.output_reader = threading.Thread(
            target=cls._read_server_output, daemon=True
        )
        cls.output_reader.start()

        deadline = time.monotonic() + 10.0
        listening_pattern = re.compile(
            r"Listening for DoIP vehicle-identification requests on UDP port "
            r"(\d+) and TCP connections on port (\d+)"
        )
        try:
            while time.monotonic() < deadline:
                if cls.server_process.poll() is not None:
                    raise RuntimeError("DoIP server exited during startup")
                try:
                    line = cls.output_queue.get(timeout=max(0.01, deadline - time.monotonic()))
                except queue.Empty as error:
                    raise RuntimeError("Timed out waiting for the DoIP server to start") from error
                if line is None:
                    raise RuntimeError("DoIP server closed its output during startup")
                cls.server_output.append(line)
                match = listening_pattern.search(line)
                if match:
                    cls.udp_port = int(match.group(1))
                    cls.tcp_port = int(match.group(2))
                    return
            raise RuntimeError("Timed out waiting for the DoIP server to start")
        except Exception:
            cls._stop_server()
            raise

    @classmethod
    def tearDownClass(cls):
        cls._stop_server()

    @classmethod
    def _read_server_output(cls):
        if cls.server_process is None or cls.server_process.stdout is None:
            return
        for line in cls.server_process.stdout:
            cls.output_queue.put(line)
        cls.output_queue.put(None)

    @classmethod
    def _stop_server(cls):
        if cls.server_process is None:
            return
        if cls.server_process.poll() is None:
            cls.server_process.terminate()
            try:
                cls.server_process.wait(timeout=5.0)
            except subprocess.TimeoutExpired:
                cls.server_process.kill()
                cls.server_process.wait(timeout=5.0)
        if cls.output_reader is not None:
            cls.output_reader.join(timeout=1.0)

    def test_discover_reports_vam_source_and_logical_address(self):
        host, logical_address = doip_tester.discover_vehicle(
            "127.0.0.1", self.udp_port, 3.0
        )
        self.assertEqual(host, "127.0.0.1")
        self.assertEqual(logical_address, 0x1001)

    def test_demo_host_flag_connects(self):
        result = subprocess.run(
            [
                sys.executable,
                str(TESTER_SCRIPT),
                "demo",
                "--host",
                "127.0.0.1",
                "--port",
                str(self.tcp_port),
            ],
            cwd=REPOSITORY_ROOT,
            capture_output=True,
            text=True,
            timeout=15.0,
            check=False,
        )
        self.assertEqual(
            result.returncode,
            0,
            msg=f"Tester failed:\n{result.stdout}\n{result.stderr}",
        )
        self.assertIn("Routing activation succeeded", result.stdout)

    def test_discover_requires_broadcast(self):
        result = subprocess.run(
            [sys.executable, str(TESTER_SCRIPT), "demo", "--discover"],
            cwd=REPOSITORY_ROOT,
            capture_output=True,
            text=True,
            timeout=15.0,
            check=False,
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("--broadcast", result.stderr)

    def test_local_demo_completes_and_verifies_did_write(self):
        result = subprocess.run(
            [
                sys.executable,
                str(TESTER_SCRIPT),
                "demo",
                "--port",
                str(self.tcp_port),
            ],
            cwd=REPOSITORY_ROOT,
            capture_output=True,
            text=True,
            timeout=15.0,
            check=False,
        )
        self.assertEqual(
            result.returncode,
            0,
            msg=f"Tester failed:\n{result.stdout}\n{result.stderr}",
        )
        self.assertIn("DID F1A0 readback: 11 22 33 44", result.stdout)
        self.assertIn("Configured DTC count: 10", result.stdout)

    def test_bootloader_security_access_requires_programming_session(self):
        with doip_tester.DoipClient(
            self.tcp_port, tester_address=0x0E00, ecu_address=0x1001, timeout=3.0
        ) as client:
            client.activate_routing()
            self.assertEqual(
                client.diagnostic(bytes.fromhex("27 11")),
                bytes.fromhex("7F 27 22"),
            )
            self.assertEqual(
                client.diagnostic(bytes.fromhex("10 02")),
                bytes.fromhex("50 02 00 32 01 F4"),
            )
            seed_response = client.diagnostic(bytes.fromhex("27 11"))
            self.assertEqual(seed_response[:2], bytes.fromhex("67 11"))
            self.assertEqual(len(seed_response), 6)
            seed = int.from_bytes(seed_response[2:], byteorder="big")
            key = seed ^ doip_tester.SECURITY_KEY_MASK
            key_request = bytes([0x27, 0x12]) + key.to_bytes(4, byteorder="big")
            self.assertEqual(
                client.diagnostic(key_request),
                bytes.fromhex("67 12"),
            )


class DoipClientCloseTest(unittest.TestCase):
    def _accepted_pair(self, timeout):
        listener = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        listener.bind(("127.0.0.1", 0))
        listener.listen(1)
        listener.settimeout(5.0)
        client = doip_tester.DoipClient(
            listener.getsockname()[1],
            tester_address=0x0E00,
            ecu_address=0x1001,
            timeout=timeout,
        )
        try:
            client.__enter__()
            peer, _address = listener.accept()
        except BaseException:
            listener.close()
            if client.connection is not None:
                client.__exit__(None, None, None)
            raise
        listener.close()
        return client, peer

    def test_exit_waits_for_the_peer_fin(self):
        client, peer = self._accepted_pair(3.0)
        peer_closed = threading.Event()

        def close_after_client_fin():
            try:
                while peer.recv(4096):
                    pass
                time.sleep(0.4)
                peer.close()
            finally:
                peer_closed.set()

        worker = threading.Thread(target=close_after_client_fin, daemon=True)
        worker.start()
        started = time.monotonic()
        client.__exit__(None, None, None)
        elapsed = time.monotonic() - started
        self.assertTrue(peer_closed.wait(1.0))
        worker.join(1.0)
        self.assertGreaterEqual(elapsed, 0.3)
        self.assertLess(elapsed, 2.0)
        self.assertIsNone(client.connection)

    def test_exit_returns_on_timeout_when_the_peer_does_not_fin(self):
        client, peer = self._accepted_pair(0.4)
        fd = client.connection.fileno()
        try:
            started = time.monotonic()
            client.__exit__(None, None, None)
            elapsed = time.monotonic() - started
        finally:
            peer.close()
        self.assertGreaterEqual(elapsed, 0.3)
        self.assertLess(elapsed, 2.0)
        self.assertIsNone(client.connection)
        with self.assertRaises(OSError):
            os.fstat(fd)

    def test_exit_reads_bytes_sent_before_the_peer_fin(self):
        client, peer = self._accepted_pair(2.0)

        def send_then_close():
            while peer.recv(4096):
                pass
            peer.sendall(b"trailing")
            peer.close()

        worker = threading.Thread(target=send_then_close, daemon=True)
        worker.start()
        started = time.monotonic()
        client.__exit__(None, None, None)
        elapsed = time.monotonic() - started
        worker.join(1.0)
        self.assertFalse(worker.is_alive())
        self.assertLess(elapsed, 1.5)
        self.assertIsNone(client.connection)

    def test_exit_closes_socket_when_the_wait_times_out(self):
        client = doip_tester.DoipClient(1, 0x0E00, 0x1001, timeout=0.2)
        events = []

        class _Socket:
            def settimeout(self, timeout):
                events.append(("timeout", timeout))

            def shutdown(self, how):
                events.append(("shutdown", how))

            def recv(self, _size):
                events.append("recv")
                raise socket.timeout("timed out")

            def close(self):
                events.append("close")

        client.connection = _Socket()
        client.__exit__(None, None, None)
        self.assertEqual(
            events,
            [("timeout", 0.2), ("shutdown", socket.SHUT_WR), "recv", "close"],
        )
        self.assertIsNone(client.connection)

    def test_exit_closes_socket_when_shutdown_fails(self):
        client = doip_tester.DoipClient(1, 0x0E00, 0x1001, timeout=0.2)
        events = []

        class _Socket:
            def settimeout(self, _timeout):
                events.append("timeout")

            def shutdown(self, _how):
                raise OSError("connection reset")

            def recv(self, _size):
                events.append("recv")

            def close(self):
                events.append("close")

        client.connection = _Socket()
        client.__exit__(None, None, None)
        self.assertEqual(events, ["timeout", "close"])
        self.assertIsNone(client.connection)

    def test_exit_does_not_replace_the_demo_exception(self):
        listener = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        listener.bind(("127.0.0.1", 0))
        listener.listen(1)
        listener.settimeout(5.0)
        client = doip_tester.DoipClient(
            listener.getsockname()[1],
            tester_address=0x0E00,
            ecu_address=0x1001,
            timeout=2.0,
        )

        def close_after_client_fin():
            peer, _address = listener.accept()
            listener.close()
            try:
                while peer.recv(4096):
                    pass
            finally:
                peer.close()

        worker = threading.Thread(target=close_after_client_fin, daemon=True)
        worker.start()
        with self.assertRaises(RuntimeError):
            with client:
                raise RuntimeError("demo failed")
        worker.join(2.0)
        self.assertFalse(worker.is_alive())
        self.assertIsNone(client.connection)

    def test_exit_without_a_connection_does_nothing(self):
        client = doip_tester.DoipClient(1, 0x0E00, 0x1001, timeout=0.2)
        client.__exit__(None, None, None)
        self.assertIsNone(client.connection)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, help="path to the built doip_server executable")
    parser.add_argument("--config", required=True, help="path to the ECU configuration JSON")
    args = parser.parse_args()

    DoipTesterIntegration.server_path = Path(args.server).resolve()
    DoipTesterIntegration.config_path = Path(args.config).resolve()
    if not DoipTesterIntegration.server_path.is_file():
        parser.error(f"server executable not found: {DoipTesterIntegration.server_path}")
    if not DoipTesterIntegration.config_path.is_file():
        parser.error(f"ECU configuration not found: {DoipTesterIntegration.config_path}")
    unittest.main(argv=[sys.argv[0]])


if __name__ == "__main__":
    main()
