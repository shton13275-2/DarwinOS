#!/usr/bin/env python3
"""Boot a Debian live ISO with OVMF and QEMU TCG until the Linux kernel starts."""
from __future__ import annotations

import argparse
import errno
import json
import shutil
import socket
import subprocess
import tempfile
import time
from pathlib import Path


def qmp_read_message(sock: socket.socket, buffer: bytearray) -> dict:
    """Read one newline-delimited QMP JSON message."""
    while b"\n" not in buffer:
        chunk = sock.recv(65536)
        if not chunk:
            raise ConnectionError("QMP socket closed before a complete response")
        buffer.extend(chunk)
    line, _, remainder = buffer.partition(b"\n")
    buffer[:] = remainder
    return json.loads(line)


def qmp_command(sock: socket.socket, buffer: bytearray, execute: str, arguments: dict | None = None) -> dict:
    request = {"execute": execute}
    if arguments is not None:
        request["arguments"] = arguments
    sock.sendall((json.dumps(request) + "\r\n").encode("utf-8"))
    while True:
        response = qmp_read_message(sock, buffer)
        if "return" in response:
            return response
        if "error" in response:
            raise RuntimeError(f"QMP {execute} failed: {response['error']}")


def qmp_connect(qmp_socket: Path, timeout: float = 30) -> tuple[socket.socket, bytearray, dict]:
    """Wait for QEMU's Unix socket, connect in blocking mode, then negotiate QMP."""
    deadline = time.monotonic() + timeout
    last_error: Exception | None = None
    while time.monotonic() < deadline:
        if not qmp_socket.exists():
            time.sleep(0.2)
            continue
        connection = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        try:
            # Keep connect() blocking: timeout-mode sockets can surface EAGAIN
            # on a not-yet-accepting Unix-domain QMP listener.
            connection.connect(str(qmp_socket))
            connection.settimeout(5)
            buffer = bytearray()
            greeting = qmp_read_message(connection, buffer)
            if "QMP" not in greeting:
                raise RuntimeError(f"Unexpected QMP greeting: {greeting}")
            qmp_command(connection, buffer, "qmp_capabilities")
            return connection, buffer, greeting
        except (OSError, socket.timeout, ValueError, ConnectionError, RuntimeError) as error:
            last_error = error
            connection.close()
            if isinstance(error, RuntimeError) and "Unexpected QMP greeting" in str(error):
                raise
            if isinstance(error, OSError) and error.errno not in (
                errno.EAGAIN, errno.EWOULDBLOCK, errno.ECONNREFUSED, errno.ENOENT
            ):
                raise
            time.sleep(0.25)
    raise TimeoutError(f"Could not connect/negotiate QMP within {timeout}s: {last_error}")


def send_boot_enter(qmp_socket: Path) -> str:
    """Press Enter at the Debian live boot menu so the guest actually boots."""
    connection, buffer, greeting = qmp_connect(qmp_socket)
    try:
        # Send through both QEMU's HMP keyboard path and QMP input API.
        # Some headless OVMF/GRUB combinations acknowledge QMP input while
        # the boot menu does not consume the event on the first attempt.
        hmp_response = qmp_command(
            connection,
            buffer,
            "human-monitor-command",
            {"command-line": "sendkey ret 500"},
        )
        qmp_response = qmp_command(
            connection,
            buffer,
            "send-key",
            {"keys": [{"type": "qcode", "data": "ret"}], "hold-time": 500},
        )
        return json.dumps({
            "greeting": greeting,
            "hmp_sendkey": hmp_response,
            "qmp_send_key": qmp_response,
        })
    finally:
        connection.close()


def capture_screenshot(qmp_socket: Path, screenshot: Path) -> str:
    """Capture the VGA framebuffer through QMP."""
    connection, buffer, greeting = qmp_connect(qmp_socket)
    try:
        response = qmp_command(
            connection,
            buffer,
            "human-monitor-command",
            {"command-line": f"screendump {screenshot}"},
        )
        return json.dumps({"greeting": greeting, "screendump": response})
    finally:
        connection.close()


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--iso", required=True, type=Path)
    parser.add_argument("--ovmf-code", required=True, type=Path)
    parser.add_argument("--ovmf-vars", required=True, type=Path)
    parser.add_argument("--report", type=Path, default=Path("dist/qemu-uefi-smoke-report.json"))
    parser.add_argument("--serial-log", type=Path, default=Path("dist/qemu-uefi-serial.log"))
    parser.add_argument("--screenshot", type=Path, default=Path("dist/qemu-uefi-screen.ppm"))
    parser.add_argument("--timeout", type=int, default=180)
    parser.add_argument("--boot-key-delay", type=float, default=8)
    args = parser.parse_args()

    for label, path in (("ISO", args.iso), ("OVMF code", args.ovmf_code), ("OVMF vars", args.ovmf_vars)):
        if not path.is_file() or path.stat().st_size == 0:
            raise SystemExit(f"{label} is missing or empty: {path}")

    qemu = shutil.which("qemu-system-x86_64")
    if not qemu:
        raise SystemExit("qemu-system-x86_64 was not found in PATH")

    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.serial_log.parent.mkdir(parents=True, exist_ok=True)
    args.screenshot.parent.mkdir(parents=True, exist_ok=True)
    result = {
        "iso": str(args.iso),
        "acceleration": "tcg",
        "firmware": str(args.ovmf_code),
        "timeout_seconds": args.timeout,
        "boot_key": "ret",
        "boot_key_delay_seconds": args.boot_key_delay,
        "boot_key_sent": False,
        "boot_key_attempts": 0,
        "boot_key_responses": [],
        "kernel_started": False,
        "desktop_session_started": False,
        "darwinos_launcher_alive": False,
        "first_boot_setup_complete": False,
    }

    with tempfile.TemporaryDirectory(prefix="darwinos-ovmf-") as temp_dir:
        vars_copy = Path(temp_dir) / "OVMF_VARS.fd"
        qmp_socket = Path(temp_dir) / "qemu-qmp.sock"
        shutil.copyfile(args.ovmf_vars, vars_copy)
        command = [
            qemu,
            "-machine", "q35,accel=tcg",
            "-cpu", "max",
            "-m", "2048",
            "-smp", "2",
            "-drive", f"if=pflash,format=raw,readonly=on,file={args.ovmf_code}",
            "-drive", f"if=pflash,format=raw,file={vars_copy}",
            "-cdrom", str(args.iso),
            "-boot", "order=d",
            "-display", "none",
            "-serial", f"file:{args.serial_log}",
            "-qmp", f"unix:{qmp_socket},server=on,wait=off",
            "-no-reboot",
            "-no-shutdown",
        ]
        result["command"] = command
        started = time.monotonic()
        process = subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
        try:
            last_boot_key_at = float("-inf")
            while time.monotonic() - started < args.timeout:
                elapsed = time.monotonic() - started
                # Retry Enter while waiting for the live boot menu to hand off
                # to the kernel. Keep attempts bounded and record each result.
                if (
                    elapsed >= args.boot_key_delay
                    and result["boot_key_attempts"] < 8
                    and elapsed - last_boot_key_at >= 5
                ):
                    try:
                        response = send_boot_enter(qmp_socket)
                        result["boot_key_sent"] = True
                        result["boot_key_responses"].append({
                            "at_seconds": round(elapsed, 2),
                            "response": response,
                        })
                        result["boot_key_sent_at_seconds"] = round(elapsed, 2)
                    except (OSError, socket.timeout, ValueError, RuntimeError, ConnectionError, TimeoutError) as error:
                        result["boot_key_responses"].append({
                            "at_seconds": round(elapsed, 2),
                            "error": str(error),
                        })
                    result["boot_key_attempts"] += 1
                    last_boot_key_at = elapsed
                if args.serial_log.exists():
                    try:
                        serial_text = args.serial_log.read_text(errors="replace")
                    except OSError:
                        serial_text = ""
                    if "Linux version " in serial_text:
                        result["kernel_started"] = True
                    if "DARWINOS_XINIT_STARTED" in serial_text:
                        result["desktop_session_started"] = True
                    if "DARWINOS_LAUNCHER_ALIVE" in serial_text:
                        result["darwinos_launcher_alive"] = True
                    if "DARWINOS_FIRSTBOOT_SETUP_COMPLETE" in serial_text:
                        result["first_boot_setup_complete"] = True
                    if result["darwinos_launcher_alive"]:
                        result["elapsed_seconds"] = round(time.monotonic() - started, 2)
                        break
                    if result["kernel_started"] and elapsed > 120:
                        result["desktop_start_timeout"] = True
                        break
                if process.poll() is not None:
                    result["qemu_exit_code"] = process.returncode
                    break
                time.sleep(1)
        finally:
            try:
                result["qmp_screenshot_response"] = capture_screenshot(qmp_socket, args.screenshot)
            except (OSError, socket.timeout, ValueError, RuntimeError, ConnectionError, TimeoutError) as error:
                result["screenshot_error"] = str(error)
            result["screenshot_created"] = args.screenshot.is_file() and args.screenshot.stat().st_size > 0
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait(timeout=5)
            stderr = process.stderr.read() if process.stderr else ""
            result["qemu_stderr_tail"] = stderr[-4000:]

    if args.serial_log.exists():
        serial_text = args.serial_log.read_text(errors="replace")
        result["serial_log_bytes"] = len(serial_text.encode("utf-8", errors="replace"))
        result["serial_log_tail"] = serial_text[-4000:]
    else:
        result["serial_log_bytes"] = 0

    result["screenshot"] = str(args.screenshot)
    args.report.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    if not result["kernel_started"] or not result["first_boot_setup_complete"] or not result["desktop_session_started"] or not result["darwinos_launcher_alive"]:
        print(json.dumps(result, indent=2))
        return 1

    print(f"QEMU UEFI/TCG smoke test passed: Linux kernel started in {result['elapsed_seconds']} seconds")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
