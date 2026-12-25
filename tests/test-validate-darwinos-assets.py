#!/usr/bin/env python3
"""Unit tests for validate-darwinos-assets.py; uses temporary synthetic assets."""

import importlib.util
import plistlib
import tempfile
import unittest
from unittest import mock
from pathlib import Path

SCRIPT = Path(__file__).resolve().parent.parent / "scripts" / "validate-darwinos-assets.py"
SPEC = importlib.util.spec_from_file_location("asset_validator", SCRIPT)
validator = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(validator)


class AssetValidatorTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.efi_root = self.root / "volume"
        oc = self.efi_root / "EFI" / "OC"
        (self.efi_root / "EFI" / "BOOT").mkdir(parents=True)
        (oc / "Drivers").mkdir(parents=True)
        (oc / "Kexts" / "Lilu.kext").mkdir(parents=True)
        (self.efi_root / "EFI" / "BOOT" / "BOOTx64.efi").write_bytes(b"fixture")
        (oc / "OpenCore.efi").write_bytes(b"fixture")
        (oc / "Drivers" / "OpenRuntime.efi").write_bytes(b"fixture")
        config = {
            "UEFI": {"Drivers": ["OpenRuntime.efi"]},
            "Kernel": {"Add": [{"BundlePath": "Lilu.kext", "Enabled": True}]},
        }
        with (oc / "config.plist").open("wb") as stream:
            plistlib.dump(config, stream)
        self.recovery = self.root / "recovery"
        self.recovery.mkdir()
        (self.recovery / "BaseSystem.dmg").write_bytes(b"dmg")
        (self.recovery / "BaseSystem.chunklist").write_bytes(b"chunklist")

    def test_valid_efi_and_recovery(self):
        report = {"checks": []}
        validator.validate_efi(self.efi_root, report)
        validator.validate_recovery(self.recovery, report)
        self.assertTrue(report["checks"])
        self.assertFalse(any(item["status"] == "failed" for item in report["checks"]))


    def test_config_diagnostics_warn_when_all_acpi_entries_disabled(self):
        config = {
            "ACPI": {"Add": [{"Path": "SSDT-Test.aml", "Enabled": False}]},
            "Kernel": {"Add": [{"BundlePath": "Lilu.kext", "Enabled": True}]},
            "UEFI": {"Drivers": [{"Path": "OpenRuntime.efi", "Enabled": True}]},
        }
        report = {"checks": []}
        validator.validate_config_diagnostics(config, report)
        check = next(item for item in report["checks"] if item["name"] == "opencore-acpi-enabled")
        self.assertEqual(check["status"], "warning")
        self.assertEqual(report["configSummary"]["enabledKernelAddEntries"], 1)

    def test_config_diagnostics_detect_duplicate_paths(self):
        config = {
            "ACPI": {"Add": []},
            "Kernel": {"Add": [
                {"BundlePath": "Lilu.kext", "Enabled": True},
                {"BundlePath": "lilu.kext", "Enabled": False},
            ]},
            "UEFI": {"Drivers": []},
        }
        report = {"checks": []}
        validator.validate_config_diagnostics(config, report)
        check = next(item for item in report["checks"] if item["name"] == "opencore-kext-duplicates")
        self.assertEqual(check["status"], "warning")

    def test_recovery_readiness_checks_required_open_core_components(self):
        config = {
            "ACPI": {"Add": []},
            "Kernel": {"Add": [
                {"BundlePath": "Kexts\\\\Lilu.kext", "Enabled": True},
                {"BundlePath": "Kexts\\\\VirtualSMC.kext", "Enabled": True},
            ]},
            "UEFI": {"Drivers": [
                {"Path": "Drivers\\\\OpenRuntime.efi", "Enabled": True},
                {"Path": "Drivers\\\\OpenHfsPlus.efi", "Enabled": True},
            ]},
            "PlatformInfo": {"Generic": {"SystemProductName": "iMac19,1"}},
        }
        report = {"checks": []}
        validator.validate_config_diagnostics(config, report)
        checks = {item["name"]: item["status"] for item in report["checks"]}
        self.assertEqual(checks["opencore-openruntime"], "passed")
        self.assertEqual(checks["opencore-hfs-driver"], "passed")
        self.assertEqual(checks["opencore-virtualsmc"], "passed")
        self.assertEqual(checks["opencore-virtualsmc-dependency"], "passed")
        self.assertEqual(checks["opencore-smbios-product"], "passed")

    def test_recovery_readiness_warns_when_open_core_components_are_missing(self):
        config = {
            "ACPI": {"Add": []},
            "Kernel": {"Add": []},
            "UEFI": {"Drivers": []},
            "PlatformInfo": {"Generic": {}},
        }
        report = {"checks": []}
        validator.validate_config_diagnostics(config, report)
        checks = {item["name"]: item["status"] for item in report["checks"]}
        self.assertEqual(checks["opencore-openruntime"], "warning")
        self.assertEqual(checks["opencore-hfs-driver"], "warning")
        self.assertEqual(checks["opencore-virtualsmc"], "warning")
        self.assertEqual(checks["opencore-smbios-product"], "warning")

    def test_config_diagnostics_summary_never_contains_platform_identifiers(self):
        config = {
            "ACPI": {"Add": []},
            "Kernel": {"Add": []},
            "UEFI": {"Drivers": []},
            "PlatformInfo": {"Generic": {
                "SystemSerialNumber": "PRIVATE-SERIAL",
                "MLB": "PRIVATE-MLB",
                "SystemUUID": "PRIVATE-UUID",
            }},
        }
        report = {"checks": []}
        validator.validate_config_diagnostics(config, report)
        serialized = __import__("json").dumps(report)
        self.assertNotIn("PRIVATE-SERIAL", serialized)
        self.assertNotIn("PRIVATE-MLB", serialized)
        self.assertNotIn("PRIVATE-UUID", serialized)
        self.assertTrue(report["configSummary"]["platformInfoIdentifiersRedacted"])

    def test_standalone_config_plist_validation(self):
        config_path = self.efi_root / "EFI" / "OC" / "config.plist"
        report = {"checks": []}
        config = validator.validate_config_file(config_path, report)
        self.assertIsInstance(config, dict)
        self.assertEqual(report["checks"][0]["name"], "opencore-config-plist")
        self.assertEqual(report["checks"][0]["status"], "passed")

    def test_standalone_config_plist_rejects_invalid_file(self):
        invalid = self.root / "invalid.plist"
        invalid.write_text("not a plist", encoding="utf-8")
        report = {"checks": []}
        self.assertIsNone(validator.validate_config_file(invalid, report))
        self.assertEqual(report["checks"][0]["status"], "failed")

    def test_standalone_config_runs_ocvalidate(self):
        config_path = self.efi_root / "EFI" / "OC" / "config.plist"
        result = __import__("subprocess").CompletedProcess(
            args=["ocvalidate"], returncode=0, stdout="No issues found.", stderr=""
        )
        with mock.patch.object(validator.subprocess, "run", return_value=result) as run:
            report = {"checks": []}
            validator.validate_config_file(config_path, report, "ocvalidate")
        run.assert_called_once()
        schema = next(item for item in report["checks"] if item["name"] == "opencore-schema")
        self.assertEqual(schema["status"], "passed")

    def test_ocvalidate_success_is_reported(self):
        result = __import__("subprocess").CompletedProcess(
            args=["ocvalidate"], returncode=0, stdout="No issues found.", stderr=""
        )
        with mock.patch.object(validator.subprocess, "run", return_value=result):
            report = {"checks": []}
            validator.validate_efi(self.efi_root, report, "ocvalidate")
        schema = next(item for item in report["checks"] if item["name"] == "opencore-schema")
        self.assertEqual(schema["status"], "passed")
        self.assertIn("No issues found", schema["detail"])

    def test_ocvalidate_failure_is_reported(self):
        result = __import__("subprocess").CompletedProcess(
            args=["ocvalidate"], returncode=1, stdout="", stderr="Invalid key."
        )
        with mock.patch.object(validator.subprocess, "run", return_value=result):
            report = {"checks": []}
            validator.validate_efi(self.efi_root, report, "ocvalidate")
        schema = next(item for item in report["checks"] if item["name"] == "opencore-schema")
        self.assertEqual(schema["status"], "failed")
        self.assertIn("Invalid key", schema["detail"])

    def test_disabled_driver_does_not_require_binary(self):
        oc = self.efi_root / "EFI" / "OC"
        config_path = oc / "config.plist"
        config = plistlib.load(config_path.open("rb"))
        config["UEFI"]["Drivers"].append({"Path": "ExFatDxe.efi", "Enabled": False})
        with config_path.open("wb") as stream:
            plistlib.dump(config, stream)
        report = {"checks": []}
        validator.validate_efi(self.efi_root, report)
        result = next(item for item in report["checks"] if item["name"] == "opencore-drivers")
        self.assertEqual(result["status"], "passed")

    def test_platform_info_boolean_switch_is_valid(self):
        config = {
            "ACPI": {"Add": []},
            "Booter": {},
            "DeviceProperties": {},
            "Kernel": {"Add": []},
            "Misc": {"Boot": {}, "Debug": {}, "Entries": [], "Security": {}, "Tools": []},
            "NVRAM": {"Add": {}, "Delete": {}, "LegacySchema": {}},
            "PlatformInfo": {"Generic": {}, "UpdateSMBIOS": True},
            "UEFI": {"Drivers": [], "Entries": [], "Protocols": {}, "Quirks": {}},
        }
        report = {"checks": []}
        validator.validate_config_diagnostics(config, report)
        result = next(item for item in report["checks"] if item["name"] == "opencore-config-structure")
        self.assertEqual(result["status"], "passed")

    def test_missing_configured_driver_is_reported(self):
        (self.efi_root / "EFI" / "OC" / "Drivers" / "OpenRuntime.efi").unlink()
        report = {"checks": []}
        validator.validate_efi(self.efi_root, report)
        result = next(item for item in report["checks"] if item["name"] == "opencore-drivers")
        self.assertEqual(result["status"], "failed")

    def test_missing_recovery_chunklist_is_reported(self):
        (self.recovery / "BaseSystem.chunklist").unlink()
        report = {"checks": []}
        validator.validate_recovery(self.recovery, report)
        self.assertEqual(report["checks"][0]["status"], "failed")


if __name__ == "__main__":
    unittest.main(verbosity=2)
