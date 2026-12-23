#!/usr/bin/env python3
"""Boot a Debian live ISO with OVMF and QEMU TCG until the Linux kernel starts."""
from __future__ import annotations

import argparse
import json
import shutil
import socket
import subprocess
import tempfile
import time
from pathlib import Path


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--iso", required=True, type=Path)
    parser.add_argument("--ovmf-code", required=True, type=Path)
    parser.add_argument("--ovmf-vars", required=True, type=Path)
    parser.add_argument("--report", type=Path, default=Path("dist/qemu-uefi-smoke-report.json"))
    parser.add_argument("--serial-log", type=Path, default=Path("dist/qemu-uefi-serial.log"))
    parser.add_argument("--screenshot", type=Path, default=Path("dist/qemu-uefi-screen.ppm"))
    parser.add_argument("--timeout", type=int, default=120)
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
        "kernel_started": False,
    }

    with tempfile.TemporaryDirectory(prefix="darwinos-ovmf-") as temp_dir:
        vars_copy = Path(temp_dir) / "OVMF_VARS.fd"
        monitor_socket = Path(temp_dir) / "qemu-monitor.sock"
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
            "-monitor", f"unix:{monitor_socket},server=on,wait=off",
            "-no-reboot",
            "-no-shutdown",
        ]
        result["command"] = command
        started = time.monotonic()
        process = subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
        try:
            while time.monotonic() - started < args.timeout:
                if args.serial_log.exists():
                    try:
                        serial_text = args.serial_log.read_text(errors="replace")
                    except OSError:
                        serial_text = ""
                    if "Linux version " in serial_text:
                        result["kernel_started"] = True
                        result["elapsed_seconds"] = round(time.monotonic() - started, 2)
                        break
                if process.poll() is not None:
                    result["qemu_exit_code"] = process.returncode
                    break
                time.sleep(1)
        finally:
            # Capture the firmware/GRUB screen before stopping QEMU. This helps
            # distinguish a silent serial console from a genuine boot hang.
            try:
                deadline = time.monotonic() + 5
                while not monitor_socket.exists() and time.monotonic() < deadline:
                    time.sleep(0.1)
                with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as monitor:
                    monitor.settimeout(3)
                    monitor.connect(str(monitor_socket))
                    monitor.sendall(f"screendump {args.screenshot}\n".encode())
                    try:
                        result["monitor_response"] = monitor.recv(4096).decode("utf-8", errors="replace")
                    except socket.timeout:
                        result["monitor_response"] = "monitor response timed out"
            except (OSError, socket.timeout) as error:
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
    if not result["kernel_started"]:
        print(json.dumps(result, indent=2))
        return 1

    print(f"QEMU UEFI/TCG smoke test passed: Linux kernel started in {result['elapsed_seconds']} seconds")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
