#!/usr/bin/env python3
"""Tests how tests/iso/boot-image.py judges a report. scripts.bats runs this."""

import importlib.util
import pathlib
import unittest

SOURCE = pathlib.Path(__file__).resolve().parents[3] / "tests/iso/boot-image.py"
spec = importlib.util.spec_from_file_location("boot_image", SOURCE)
boot_image = importlib.util.module_from_spec(spec)
spec.loader.exec_module(boot_image)

SCREEN = {"width": 1280, "height": 800, "colours": 5000, "main_colour": "#101010", "main_colour_share": 0.4, "problem": None}
HEALTHY = {
    "collector": "desktop up for 30 seconds",
    "system-state": "running",
    "sessions": "User=1000\nName=nexus\nClass=user\nType=wayland\nActive=yes\nSeat=seat0\n",
    "samples": "sample 1 running\nkwin_wayland 10 1 1000\nplasmashell 11 1 1000",
    "user-restarts": "Id=plasma-kwin_wayland.service\nActiveState=active\nNRestarts=0\n\n"
    "Id=plasma-plasmashell.service\nActiveState=active\nNRestarts=0",
    "panels": "1",
    "os-release": "ID=nexus",
    "firmware": "uefi",
}


def failed_checks(emulated=False, **changes):
    texts = HEALTHY | {name.replace("_", "-"): text for name, text in changes.items()}
    sections = {name: {"out": text, "err": "", "status": 0} for name, text in texts.items()}
    system = boot_image.summarise_system(sections)
    checks, _ = boot_image.judge(system, SCREEN, "uefi", emulated=emulated)
    return [check["name"] for check in checks if not check["passed"]]


class JudgeTest(unittest.TestCase):
    def test_healthy_desktop_passes(self):
        self.assertEqual(failed_checks(), [])

    def test_each_defect_fails(self):
        cases = {
            "panel": {"panels": "0"},
            "stable desktop": {"collector": "deadline reached"},
            "crashes": {"crashes": "file /var/crash/plasmashell.crash"},
            "NEXUS OS": {"os_release": "ID=ubuntu"},
            "user units": {"user_failed_units": "plasma-ksplash.service loaded failed"},
            "system units": {"failed_units": "cups.service loaded failed"},
        }
        for name, change in cases.items():
            with self.subTest(name):
                self.assertEqual(failed_checks(**change), [name])

    def test_unknown_restarts_fail(self):
        self.assertEqual(failed_checks(user_restarts=""), ["kwin_wayland", "plasmashell"])

    def test_slow_emulation_excuses_user_units_only(self):
        self.assertEqual(failed_checks(emulated=True, user_failed_units="a.service failed"), [])


if __name__ == "__main__":
    unittest.main()
