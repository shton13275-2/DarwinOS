#!/usr/bin/env python3
"""Validate supplied OpenCore EFI and macOS Recovery files without booting a guest."""

import argparse
import json
import os
import plistlib
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path


def add_check(report, name, status, detail):
    report["checks"].append({"name": name, "status": status, "detail": detail})


def safe_relative(value):
    path = Path(value)
    if path.is_absolute() or ".." in path.parts:
        raise ValueError(f"unsafe relative path: {value}")
    return path


def validate_config_diagnostics(config, report):
    """Add privacy-safe structural diagnostics; warnings never rewrite the user's config."""
    sections = {
        "ACPI": ("Add", "Delete", "Patch"),
        "Booter": ("MmioWhitelist", "Quirks"),
        "DeviceProperties": ("Add", "Delete"),
        "Kernel": ("Add", "Block", "Emulate", "Patch", "Quirks"),
        "Misc": ("Boot", "Debug", "Entries", "Security", "Tools"),
        "NVRAM": ("Add", "Delete", "LegacySchema"),
        "PlatformInfo": ("Generic", "UpdateSMBIOS"),
        "UEFI": ("Drivers", "Entries", "Protocols", "Quirks"),
    }
    malformed = []
    for section, children in sections.items():
        value = config.get(section)
        if value is None:
            malformed.append(section + " (missing)")
            continue
        if not isinstance(value, dict):
            malformed.append(section + " (must be a dictionary)")
            continue
        for child in children:
            if child not in value:
                continue
            child_value = value[child]
            # OpenCore schema includes scalar switches alongside collections.
            expected = {
                ("PlatformInfo", "UpdateSMBIOS"): bool,
                ("PlatformInfo", "UpdateDataHub"): bool,
                ("PlatformInfo", "UpdateNVRAM"): bool,
                ("PlatformInfo", "UpdateSMBIOSMode"): str,
            }.get((section, child))
            if expected is not None:
                if not isinstance(child_value, expected):
                    malformed.append(section + " -> " + child + " (invalid type)")
            elif not isinstance(child_value, (dict, list)):
                malformed.append(section + " -> " + child + " (invalid type)")
    if malformed:
        add_check(report, "opencore-config-structure", "warning",
                  "Review section structure: " + ", ".join(malformed))
    else:
        add_check(report, "opencore-config-structure", "passed",
                  "Top-level OpenCore sections and present collection types look structurally valid")

    acpi = config.get("ACPI", {})
    acpi_add = acpi.get("Add", []) if isinstance(acpi, dict) else []
    kernel = config.get("Kernel", {})
    kernel_add = kernel.get("Add", []) if isinstance(kernel, dict) else []
    uefi = config.get("UEFI", {})
    drivers = uefi.get("Drivers", []) if isinstance(uefi, dict) else []

    def entries(value, label):
        if not isinstance(value, list):
            add_check(report, label, "warning", "Expected an array; detailed entry checks skipped")
            return []
        return value

    acpi_add = entries(acpi_add, "opencore-acpi-add")
    kernel_add = entries(kernel_add, "opencore-kernel-add")
    drivers = entries(drivers, "opencore-uefi-drivers")

    def duplicate_paths(items, field, label):
        seen = set()
        duplicates = set()
        for item in items:
            value = item.get(field) if isinstance(item, dict) else (item if field == "Path" else None)
            if isinstance(value, str) and value:
                if value.casefold() in seen:
                    duplicates.add(value)
                seen.add(value.casefold())
        if duplicates:
            add_check(report, label, "warning",
                      "Duplicate configured paths: " + ", ".join(sorted(duplicates)))
        else:
            add_check(report, label, "passed", "No duplicate configured paths found")

    duplicate_paths(acpi_add, "Path", "opencore-acpi-duplicates")
    duplicate_paths(kernel_add, "BundlePath", "opencore-kext-duplicates")
    duplicate_paths(drivers, "Path", "opencore-driver-duplicates")

    enabled_acpi = sum(1 for item in acpi_add if isinstance(item, dict) and item.get("Enabled") is True)
    enabled_kexts = sum(1 for item in kernel_add if isinstance(item, dict) and item.get("Enabled") is True)
    enabled_drivers = sum(
        1 for item in drivers
        if (isinstance(item, dict) and item.get("Enabled", True) is not False)
        or isinstance(item, str)
    )
    report["configSummary"] = {
        "acpiAddEntries": len(acpi_add),
        "enabledAcpiAddEntries": enabled_acpi,
        "kernelAddEntries": len(kernel_add),
        "enabledKernelAddEntries": enabled_kexts,
        "uefiDriverEntries": len(drivers),
        "enabledUefiDriverEntries": enabled_drivers,
        "platformInfoIdentifiersRedacted": True,
    }

    # macOS 26 recovery readiness hints. These are warnings, not schema errors:
    # the validator cannot prove binary compatibility from a plist alone.
    enabled_driver_paths = []
    for item in drivers:
        if isinstance(item, str):
            enabled_driver_paths.append(item)
        elif isinstance(item, dict) and item.get("Enabled", True) is not False:
            path = item.get("Path")
            if isinstance(path, str) and path.strip():
                enabled_driver_paths.append(path)
    enabled_driver_names = {
        Path(path.replace(chr(92), "/")).name.casefold()
        for path in enabled_driver_paths
    }

    if "openruntime.efi" not in enabled_driver_names:
        add_check(report, "opencore-openruntime", "warning",
                  "OpenRuntime.efi is not listed as an enabled UEFI driver")
    else:
        add_check(report, "opencore-openruntime", "passed",
                  "OpenRuntime.efi is listed as an enabled UEFI driver")

    if not ({"hfsplus.efi", "openhfsplus.efi"} & enabled_driver_names):
        add_check(report, "opencore-hfs-driver", "warning",
                  "No enabled HFS+ UEFI driver was found; Recovery DMG discovery may fail")
    else:
        add_check(report, "opencore-hfs-driver", "passed",
                  "An HFS+ UEFI driver is listed as enabled")

    enabled_kext_names = {
        Path(item.get("BundlePath", "").replace(chr(92), "/")).name.casefold()
        for item in kernel_add
        if isinstance(item, dict)
        and item.get("Enabled") is True
        and isinstance(item.get("BundlePath"), str)
    }
    if "virtualsmc.kext" not in enabled_kext_names:
        add_check(report, "opencore-virtualsmc", "warning",
                  "VirtualSMC.kext is not listed as enabled; confirm the selected SMC implementation")
    else:
        add_check(report, "opencore-virtualsmc", "passed",
                  "VirtualSMC.kext is listed as enabled")
    if "virtualsmc.kext" in enabled_kext_names and "lilu.kext" not in enabled_kext_names:
        add_check(report, "opencore-virtualsmc-dependency", "warning",
                  "VirtualSMC is enabled without Lilu; verify the required dependency is present")
    elif "virtualsmc.kext" in enabled_kext_names:
        add_check(report, "opencore-virtualsmc-dependency", "passed",
                  "Lilu.kext is also listed as enabled with VirtualSMC")

    platform_info = config.get("PlatformInfo", {})
    generic = platform_info.get("Generic", {}) if isinstance(platform_info, dict) else {}
    product_name = generic.get("SystemProductName") if isinstance(generic, dict) else None
    if not isinstance(product_name, str) or not product_name.strip():
        add_check(report, "opencore-smbios-product", "warning",
                  "PlatformInfo -> Generic -> SystemProductName is empty")
    else:
        # Only report presence; never include serial, MLB, ROM, or UUID values.
        add_check(report, "opencore-smbios-product", "passed",
                  "PlatformInfo -> Generic -> SystemProductName is configured")
    if acpi_add and enabled_acpi == 0:
        add_check(report, "opencore-acpi-enabled", "warning",
                  "ACPI -> Add contains entries, but all are disabled")
    else:
        add_check(report, "opencore-acpi-enabled", "passed",
                  f"{enabled_acpi} ACPI -> Add entries enabled")
    if kernel_add and enabled_kexts == 0:
        add_check(report, "opencore-kexts-enabled", "warning",
                  "Kernel -> Add contains entries, but none are enabled")
    else:
        add_check(report, "opencore-kexts-enabled", "passed",
                  f"{enabled_kexts} Kernel -> Add entries enabled")


def validate_config_file(config_path, report, ocvalidate=None):
    """Parse and optionally schema-validate one standalone OpenCore config.plist."""
    config_path = Path(config_path).expanduser().resolve()
    if not config_path.is_file() or config_path.stat().st_size == 0:
        add_check(report, "opencore-config-plist", "failed", f"Missing or empty config.plist: {config_path}")
        return None
    try:
        with config_path.open("rb") as stream:
            config = plistlib.load(stream)
    except Exception as error:
        add_check(report, "opencore-config-plist", "failed", f"Could not parse config.plist: {error}")
        return None
    if not isinstance(config, dict):
        add_check(report, "opencore-config-plist", "failed", "config.plist root must be a dictionary")
        return None
    add_check(report, "opencore-config-plist", "passed", "config.plist parsed successfully")
    validate_config_diagnostics(config, report)

    if ocvalidate:
        try:
            result = subprocess.run(
                [str(ocvalidate), str(config_path)],
                capture_output=True,
                text=True,
                timeout=60,
                check=False,
            )
            output = "\n".join(part.strip() for part in (result.stdout, result.stderr) if part.strip())
            detail = output or f"ocvalidate exited with code {result.returncode}"
            add_check(report, "opencore-schema", "passed" if result.returncode == 0 else "failed", detail)
        except Exception as error:
            add_check(report, "opencore-schema", "failed", f"Could not run ocvalidate: {error}")
    return config


def validate_efi(root, report, ocvalidate=None):
    efi = root / "EFI"
    oc = efi / "OC"
    required = [efi / "BOOT" / "BOOTx64.efi", oc / "OpenCore.efi", oc / "config.plist"]
    missing = [str(path.relative_to(root)) for path in required if not path.is_file() or path.stat().st_size == 0]
    if missing:
        add_check(report, "efi-required-files", "failed", "Missing or empty: " + ", ".join(missing))
        return

    add_check(report, "efi-required-files", "passed", "BOOTx64.efi, OpenCore.efi and config.plist exist and are non-empty")
    config = validate_config_file(oc / "config.plist", report, ocvalidate)
    if config is None:
        return

    uefi = config.get("UEFI", {})
    if not isinstance(uefi, dict):
        add_check(report, "opencore-drivers", "failed", "UEFI must be a dictionary")
        drivers = None
    else:
        drivers = uefi.get("Drivers", [])
    if drivers is None:
        pass
    elif not isinstance(drivers, list):
        add_check(report, "opencore-drivers", "failed", "UEFI -> Drivers must be an array")
    else:
        missing_drivers = []
        invalid_drivers = []
        for item in drivers:
            # Disabled sample entries do not need a corresponding binary.
            if isinstance(item, dict) and item.get("Enabled") is False:
                continue
            value = item.get("Path") if isinstance(item, dict) else item
            if not isinstance(value, str) or not value.strip():
                invalid_drivers.append(repr(item))
                continue
            try:
                relative = safe_relative(value)
            except ValueError:
                invalid_drivers.append(value)
                continue
            target = oc / "Drivers" / relative
            if not target.is_file() or target.stat().st_size == 0:
                missing_drivers.append(value)
        if invalid_drivers or missing_drivers:
            details = []
            if invalid_drivers:
                details.append("invalid entries: " + ", ".join(invalid_drivers))
            if missing_drivers:
                details.append("missing/empty: " + ", ".join(missing_drivers))
            add_check(report, "opencore-drivers", "failed", "; ".join(details))
        else:
            add_check(report, "opencore-drivers", "passed", f"{len(drivers)} configured driver entries checked")

    kernel = config.get("Kernel", {})
    if not isinstance(kernel, dict):
        add_check(report, "opencore-kexts", "failed", "Kernel must be a dictionary")
        entries = None
    else:
        entries = kernel.get("Add", [])
    if entries is None:
        pass
    elif not isinstance(entries, list):
        add_check(report, "opencore-kexts", "failed", "Kernel -> Add must be an array")
    else:
        missing_kexts = []
        invalid_kexts = []
        checked = 0
        for item in entries:
            if not isinstance(item, dict):
                invalid_kexts.append(repr(item))
                continue
            if item.get("Enabled") is False:
                continue
            bundle = item.get("BundlePath")
            if not isinstance(bundle, str) or not bundle.strip():
                invalid_kexts.append(repr(item.get("BundlePath")))
                continue
            try:
                relative = safe_relative(bundle)
            except ValueError:
                invalid_kexts.append(bundle)
                continue
            checked += 1
            target = oc / "Kexts" / relative
            if not target.is_dir():
                missing_kexts.append(bundle)
        if invalid_kexts or missing_kexts:
            details = []
            if invalid_kexts:
                details.append("invalid entries: " + ", ".join(invalid_kexts))
            if missing_kexts:
                details.append("missing directories: " + ", ".join(missing_kexts))
            add_check(report, "opencore-kexts", "failed", "; ".join(details))
        else:
            add_check(report, "opencore-kexts", "passed", f"{checked} enabled kext bundle paths checked")


def validate_recovery(root, report):
    names = ("BaseSystem.dmg", "BaseSystem.chunklist")
    missing = [name for name in names if not (root / name).is_file() or (root / name).stat().st_size == 0]
    if missing:
        add_check(report, "recovery-media", "failed", "Missing or empty: " + ", ".join(missing))
    else:
        sizes = {name: (root / name).stat().st_size for name in names}
        add_check(report, "recovery-media", "passed", f"Both Recovery files exist and are non-empty; sizes={sizes}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--efi-root", help="Mounted EFI volume root containing EFI/BOOT and EFI/OC")
    parser.add_argument("--config-plist", help="Validate a standalone OpenCore config.plist without an EFI volume")
    parser.add_argument("--recovery-root", help="Directory containing BaseSystem.dmg and BaseSystem.chunklist")
    parser.add_argument("--ocvalidate", help="Path to the matching OpenCore release ocvalidate executable")
    parser.add_argument("--require-efi", action="store_true", help="Fail if --efi-root is not supplied")
    parser.add_argument("--require-config", action="store_true", help="Fail if --config-plist is not supplied")
    parser.add_argument("--require-recovery", action="store_true", help="Fail if --recovery-root is not supplied")
    parser.add_argument("--report", default="darwinos-assets-report.json")
    args = parser.parse_args()
    if args.efi_root and args.config_plist:
        parser.error("--efi-root and --config-plist cannot be used together")

    report = {
        "schemaVersion": 1,
        "generatedAtUtc": datetime.now(timezone.utc).isoformat(),
        "guestBootAttempted": False,
        "checks": [],
    }
    for label, supplied, required in (
        ("efi", args.efi_root, args.require_efi),
        ("recovery", args.recovery_root, args.require_recovery),
    ):
        if not supplied:
            status = "failed" if required else "skipped"
            add_check(report, f"{label}-input", status, "Input directory was not supplied")
            continue
        root = Path(supplied).expanduser().resolve()
        if not root.is_dir():
            add_check(report, f"{label}-input", "failed", f"Directory does not exist: {root}")
            continue
        add_check(report, f"{label}-input", "passed", str(root))
        if label == "efi":
            validate_efi(root, report, args.ocvalidate)
        else:
            validate_recovery(root, report)

    if args.config_plist:
        config_path = Path(args.config_plist).expanduser().resolve()
        if not config_path.is_file():
            add_check(report, "config-input", "failed", f"File does not exist: {config_path}")
        else:
            add_check(report, "config-input", "passed", str(config_path))
            validate_config_file(config_path, report, args.ocvalidate)
    elif args.require_config:
        add_check(report, "config-input", "failed", "config.plist input was required but not supplied")

    report["overallStatus"] = "failed" if any(c["status"] == "failed" for c in report["checks"]) else "passed"
    report_path = Path(args.report).expanduser().resolve()
    report_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))
    return 1 if report["overallStatus"] == "failed" else 0


if __name__ == "__main__":
    sys.exit(main())
