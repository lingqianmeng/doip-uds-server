#!/usr/bin/env python3
"""Exercise the local Python tester against the built DoIP server."""

import argparse
import importlib.util
import json
import queue
import re
import subprocess
import sys
import tempfile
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

    def test_startup_readiness_and_announcement_port_consistency(self):
        config = json.loads(self.config_path.read_text(encoding="utf-8"))
        config["broadcast_address"] = "127.0.0.1"

        with tempfile.TemporaryDirectory() as temp_dir:
            temp_config = Path(temp_dir) / "ecu_config.json"
            temp_config.write_text(json.dumps(config), encoding="utf-8")

            process = subprocess.Popen(
                [
                    str(self.server_path),
                    "--config",
                    str(temp_config),
                    "--bind-address",
                    "127.0.0.1",
                    "--tcp-port",
                    "0",
                    "--udp-port",
                    "0",
                ],
                cwd=REPOSITORY_ROOT,
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                text=True,
                bufsize=1,
            )
            lines_queue = queue.Queue()
            collected_output = []

            def read_lines():
                if process.stdout is None:
                    return
                for line in process.stdout:
                    lines_queue.put(line)
                lines_queue.put(None)

            reader = threading.Thread(target=read_lines, daemon=True)
            reader.start()

            listening_pattern = re.compile(
                r"Listening for DoIP vehicle-identification requests on UDP port "
                r"(\d+) and TCP connections on port (\d+)"
            )
            announcement_log_pattern = re.compile(r"announcements to 127\.0\.0\.1:(\d+)\.")
            vam_sent_pattern = re.compile(r"\[VAM startup\] Sent 1/3 to 127\.0\.0\.1:(\d+) ")

            udp_port = None
            tcp_port = None
            logged_announcement_port = None
            sent_announcement_port = None
            try:
                startup_deadline = time.monotonic() + 10.0
                while time.monotonic() < startup_deadline and (
                    udp_port is None or logged_announcement_port is None
                ):
                    if process.poll() is not None:
                        self.fail(
                            "Temporary DoIP server exited early:\n" + "".join(collected_output)
                        )
                    line = lines_queue.get(timeout=max(0.05, startup_deadline - time.monotonic()))
                    if line is None:
                        self.fail(
                            "Temporary DoIP server closed output early:\n"
                            + "".join(collected_output)
                        )
                    collected_output.append(line)
                    listening_match = listening_pattern.search(line)
                    if listening_match:
                        udp_port = int(listening_match.group(1))
                        tcp_port = int(listening_match.group(2))
                    announcement_match = announcement_log_pattern.search(line)
                    if announcement_match:
                        logged_announcement_port = int(announcement_match.group(1))

                self.assertIsNotNone(udp_port)
                self.assertIsNotNone(tcp_port)
                self.assertEqual(logged_announcement_port, udp_port)

                ready_at = time.monotonic()
                host, logical_address = doip_tester.discover_vehicle("127.0.0.1", udp_port, 1.0)
                self.assertEqual(host, "127.0.0.1")
                self.assertEqual(logical_address, 0x1001)
                with doip_tester.DoipClient(
                    tcp_port, tester_address=0x0E00, ecu_address=0x1001, timeout=1.0
                ) as client:
                    client.activate_routing()
                ready_elapsed = time.monotonic() - ready_at
                self.assertLess(
                    ready_elapsed,
                    0.9,
                    msg=(
                        f"UDP discovery + TCP routing took {ready_elapsed:.3f}s after readiness "
                        "(startup announcements should not block requests)"
                    ),
                )

                vam_deadline = time.monotonic() + 3.0
                while time.monotonic() < vam_deadline and sent_announcement_port is None:
                    try:
                        line = lines_queue.get(timeout=max(0.05, vam_deadline - time.monotonic()))
                    except queue.Empty:
                        break
                    if line is None:
                        break
                    collected_output.append(line)
                    sent_match = vam_sent_pattern.search(line)
                    if sent_match:
                        sent_announcement_port = int(sent_match.group(1))

                self.assertEqual(
                    sent_announcement_port,
                    udp_port,
                    msg=(
                        "Startup VAM destination port did not match logged UDP port:\n"
                        + "".join(collected_output)
                    ),
                )
            finally:
                if process.poll() is None:
                    process.terminate()
                    try:
                        process.wait(timeout=5.0)
                    except subprocess.TimeoutExpired:
                        process.kill()
                        process.wait(timeout=5.0)
                reader.join(timeout=1.0)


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
