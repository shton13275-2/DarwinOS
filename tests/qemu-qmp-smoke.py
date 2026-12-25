#!/usr/bin/env python3
"""Smoke-test QEMU and its QMP control channel without booting a guest OS."""

import argparse
import json
from datetime import datetime, timezone
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import time


def receive_json(connection, expected_id=None, timeout=10):
    connection.settimeout(timeout)
    buffer = b""
    while True:
        chunk = connection.recv(4096)
        if not chunk:
            raise RuntimeError("QMP connection closed unexpectedly")
        buffer += chunk
        while b"\n" in buffer:
            line, buffer = buffer.split(b"\n", 1)
            if not line.strip():
                continue
            message = json.loads(line.decode("utf-8"))
            if expected_id is None:
                return message
            if message.get("id") == expected_id:
                if "error" in message:
                    raise RuntimeError(f"QMP command failed: {message['error']}")
                return message


def send_command(connection, command, command_id):
    payload = {"execute": command, "id": command_id}
    connection.sendall((json.dumps(payload) + "\r\n").encode("utf-8"))
    return receive_json(connection, expected_id=command_id)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--qemu", default=os.environ.get("QEMU_BIN", "qemu-system-x86_64"))
    parser.add_argument("--report", default="qemu-qmp-report.json")
    args = parser.parse_args()

    qemu = shutil.which(args.qemu) if os.path.basename(args.qemu) == args.qemu else args.qemu
    if not qemu or not os.path.isfile(qemu):
        raise RuntimeError(f"QEMU executable not found: {args.qemu}")

    report = {
        "schemaVersion": 1,
        "generatedAtUtc": datetime.now(timezone.utc).isoformat(),
        "guestBootAttempted": False,
        "qemuExecutable": os.path.abspath(qemu),
        "qemuVersion": subprocess.check_output([qemu, "--version"], text=True).splitlines()[0],
        "checks": [],
    }
    def passed(name, detail):
        report["checks"].append({"name": name, "status": "passed", "detail": detail})
        print(f"PASS: {detail}")

    with tempfile.TemporaryDirectory(prefix="darwinos-qmp-") as temp_dir:
        socket_path = os.path.join(temp_dir, "qmp.sock")
        command = [
            qemu,
            "-machine", "none",
            "-accel", "tcg",
            "-nodefaults",
            "-display", "none",
            "-S",
            "-qmp", f"unix:{socket_path},server=on,wait=off",
        ]
        print("Starting QEMU without a guest OS:")
        print(" ".join(command))
        process = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        connection = None
        try:
            deadline = time.monotonic() + 15
            while time.monotonic() < deadline:
                if process.poll() is not None:
                    output = process.stdout.read() if process.stdout else ""
                    raise RuntimeError(f"QEMU exited early ({process.returncode}):\n{output}")
                if os.path.exists(socket_path):
                    try:
                        connection = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                        connection.connect(socket_path)
                        break
                    except OSError:
                        connection.close()
                        connection = None
                time.sleep(0.1)

            if connection is None:
                raise RuntimeError("Timed out waiting for QMP socket")

            greeting = receive_json(connection)
            if "QMP" not in greeting:
                raise RuntimeError(f"Unexpected QMP greeting: {greeting}")
            passed("qmp-greeting", "QMP greeting received")

            send_command(connection, "qmp_capabilities", 1)
            passed("qmp-capabilities", "QMP capabilities negotiated")

            status = send_command(connection, "query-status", 2).get("return", {})
            if status.get("status") not in ("paused", "prelaunch") or status.get("running", False):
                raise RuntimeError(f"Expected QEMU to remain stopped with -S; got: {status}")
            passed("qemu-status", f"query-status reports stopped state: {status.get('status')}")

            send_command(connection, "quit", 3)
            process.wait(timeout=10)
            if process.returncode != 0:
                raise RuntimeError(f"QEMU exited with code {process.returncode}")
            passed("qemu-shutdown", "QMP quit and clean QEMU shutdown")
        finally:
            if connection is not None:
                connection.close()
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait(timeout=5)

    report["overallStatus"] = "passed"
    report_path = os.path.abspath(args.report)
    os.makedirs(os.path.dirname(report_path) or ".", exist_ok=True)
    with open(report_path, "w", encoding="utf-8") as report_file:
        json.dump(report, report_file, indent=2)
        report_file.write("\n")
    print(f"Diagnostic report: {report_path}")


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        print(f"FAIL: {error}", file=sys.stderr)
        sys.exit(1)
