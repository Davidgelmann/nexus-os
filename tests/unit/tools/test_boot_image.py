#!/usr/bin/env python3
"""Tests for the parsing and the verdict of tests/iso/boot-image.py."""

import base64
import hashlib
import importlib.util
import json
import pathlib
import random
import struct
import unittest
import zlib

SOURCE = pathlib.Path(__file__).resolve().parents[2] / "iso" / "boot-image.py"
spec = importlib.util.spec_from_file_location("boot_image", SOURCE)
boot = importlib.util.module_from_spec(spec)
spec.loader.exec_module(boot)

SESSIONS = """Id=c1
User=120
Name=sddm
Seat=seat0
Type=wayland
Class=greeter
Active=no

Id=2
User=1000
Name=nexus
Seat=seat0
Type=wayland
Class=user
Active=yes

Id=3
User=1000
Name=nexus
Seat=
Type=unspecified
Class=manager
Active=yes
"""

# Contains the greeter's own KWin and a fork of KWin, neither a restart.
PARTS = """nexus-background 800 650 1000
nexus-panel 801 650 1000
nexus-dock 802 650 1000
nexus-launcher 803 650 1000
nexus-notifications 804 650 1000
"""
SAMPLES = f"""sample 20.10 starting
kwin_wayland 500 1 120
sample 30.10 starting
kwin_wayland 700 690 1000
sample 33.20 running
kwin_wayland 700 690 1000
kwin_wayland 720 700 1000
{PARTS}sample 36.30 running
kwin_wayland 700 690 1000
{PARTS}"""


def healthy():
    return {
        "collector": "desktop up for 30 seconds",
        "samples": SAMPLES,
        "system-state": "running",
        "jobs": "",
        "failed-units": "",
        "sessions": SESSIONS,
        "user-restarts": "\n\n".join(
            f"Id={unit}\nActiveState=active\nNRestarts=0" for unit in boot.DESKTOP.values()
        ),
        "kwin-support": json.dumps({"type": "s", "data": ["KWin\nOpenGL renderer string: llvmpipe\n"]}),
        "os-release": 'ID=nexus\nPRETTY_NAME="NEXUS OS"',
        "cmdline": "BOOT_IMAGE=/casper/vmlinuz console=tty0",
        "firmware": "uefi\nsecure_boot=0",
        "graphics": "device card0 driver=virtio-pci drm=virtio_gpu",
        "addresses": json.dumps(
            [
                {"ifname": "lo", "addr_info": [{"family": "inet", "local": "127.0.0.1"}]},
                {
                    "ifname": "enp0s3",
                    "operstate": "UP",
                    "addr_info": [{"family": "inet", "local": "10.0.2.15", "prefixlen": 24, "dynamic": True}],
                },
            ]
        ),
        "sound-cards": " 0 [Intel          ]: HDA-Intel - HDA Intel\n                      HDA Intel at 0xc0",
        "input": 'I: Bus=0011\nN: Name="AT Keyboard"\n',
        "storage": json.dumps(
            {"blockdevices": [{"name": "sda", "type": "disk", "size": 9, "children": [{"name": "sda1"}]}]}
        ),
        "architectures": "i386",
        "ntsync": "character special file 666",
        "kernel-errors": "",
    }


def report_of(outputs):
    parts = []
    for name, out in outputs.items():
        parts += [f"@@ {name}", *("|" + line for line in out.split("\n")), "!a warning", "@@end 0"]
    return "\n".join(parts) + "\n"


def serial_text(report):
    data = report.encode()
    body = base64.encodebytes(data).decode()
    return f"\n@nexus status waiting\n\n@nexus begin\n{body}\n@nexus end {hashlib.sha256(data).hexdigest()}\n"


GOOD_SCREEN = {
    "width": 1280,
    "height": 800,
    "colours": 5000,
    "main_colour": "#101010",
    "main_colour_share": 0.4,
    "problem": None,
}


def verdict(changes=None, screen=GOOD_SCREEN, firmware="uefi", secure_boot=False, emulated=False):
    sections = boot.parse_sections(report_of({**healthy(), **(changes or {})}))
    checks, findings = boot.judge(boot.summarise_system(sections), screen, firmware, secure_boot, emulated)
    return {check["name"] for check in checks if not check["passed"]}, findings


class Report(unittest.TestCase):
    def test_round_trip(self):
        report = report_of({"one": "a\n@@end 7\n\x0cb", "two": ""})
        self.assertEqual(boot.decode_report(serial_text(report)), report)
        sections = boot.parse_sections(report)
        self.assertEqual(sections["one"], {"out": "a\n@@end 7\n\x0cb", "err": "a warning", "status": 0})
        self.assertEqual(list(sections), ["one", "two"])

    def test_unfinished_report_is_not_an_error(self):
        self.assertIsNone(boot.decode_report("@nexus status waiting\n@nexus begin\nQUJD"))

    def test_damaged_report_is_an_error(self):
        text = serial_text(report_of(healthy()))
        start = text.index("begin\n") + 40
        for broken in (text[:start] + text[start + 4 :], text[:start] + "*" + text[start:]):
            with self.assertRaises(boot.ReportError):
                boot.decode_report(broken)

    def test_status_lines(self):
        self.assertEqual(boot.status_lines("noise\n@nexus status one\n@nexus status two\n"), ["one", "two"])


class Verdict(unittest.TestCase):
    def test_healthy_desktop_passes_without_findings(self):
        self.assertEqual(verdict(), (set(), []))

    def test_failed_unit(self):
        failed, _ = verdict({"failed-units": "a.service loaded failed failed A", "system-state": "degraded"})
        self.assertEqual(failed, {"system units", "system started"})

    def test_system_still_starting(self):
        self.assertEqual(verdict({"system-state": "starting"})[0], {"system started"})

    def test_x11_session(self):
        self.assertEqual(verdict({"sessions": SESSIONS.replace("Type=wayland", "Type=x11")})[0], {"Wayland session"})

    def test_greeter_is_not_a_desktop(self):
        greeter = SESSIONS.split("\n\n")[0].replace("Active=no", "Active=yes")
        self.assertEqual(verdict({"sessions": greeter})[0], {"Wayland session", *boot.DESKTOP})

    def test_inactive_session(self):
        self.assertEqual(verdict({"sessions": SESSIONS.replace("Active=yes", "Active=no")})[0], {"Wayland session"})

    def test_new_process_id_is_a_restart(self):
        samples = SAMPLES + "sample 39.40 running\nkwin_wayland 700 690 1000\n"
        samples += PARTS.replace("801", "900")
        self.assertEqual(verdict({"samples": samples})[0], {"nexus-panel"})

    def test_restart_between_samples(self):
        restarts = healthy()["user-restarts"].replace("NRestarts=0", "NRestarts=1", 1)
        self.assertEqual(verdict({"user-restarts": restarts})[0], {"kwin_wayland"})

    def test_process_that_ended(self):
        self.assertEqual(verdict({"samples": SAMPLES + "sample 39.40 running\n"})[0], set(boot.DESKTOP))

    def test_plasma_shell_beside_the_nexus_shell(self):
        samples = SAMPLES + "plasmashell 950 650 1000\n"
        self.assertEqual(verdict({"samples": samples})[0], {"NEXUS shell only"})

    def test_service_without_its_bus_name(self):
        services = healthy()["user-restarts"].replace(
            "nexus-dock.service\nActiveState=active", "nexus-dock.service\nActiveState=activating"
        )
        self.assertEqual(verdict({"user-restarts": services})[0], {"nexus-dock"})

    def test_missing_or_bad_screenshot(self):
        self.assertEqual(verdict(screen=None)[0], {"screen"})
        self.assertEqual(verdict(screen={**GOOD_SCREEN, "problem": "blank"})[0], {"screen"})

    def test_wrong_firmware(self):
        self.assertEqual(verdict(firmware="bios")[0], {"firmware"})
        self.assertEqual(verdict(secure_boot=True)[0], {"firmware"})
        self.assertEqual(verdict({"firmware": "uefi\nsecure_boot=1"}, secure_boot=True)[0], set())

    def test_empty_report_fails_every_check(self):
        checks, _ = boot.judge(boot.summarise_system({}), None, "bios")
        self.assertEqual({c["name"] for c in checks if c["passed"]}, {"system units", "user units", "crashes", "NEXUS shell only"})

    def test_defects_around_a_running_desktop(self):
        cases = {
            "stable desktop": {"collector": "deadline reached"},
            "crashes": {"crashes": "journal nexus-panel[9]: segfault at 0"},
            "NEXUS OS": {"os-release": "ID=ubuntu"},
            "user units": {"user-failed-units": "x.service loaded failed failed X"},
            "i386 enabled": {"architectures": ""},
            "ntsync loaded": {"ntsync": ""},
        }
        for name, change in cases.items():
            with self.subTest(name):
                self.assertEqual(verdict(change)[0], {name})

    def test_ntsync_that_only_root_can_open(self):
        self.assertEqual(verdict({"ntsync": "character special file 600"})[0], {"ntsync loaded"})

    def test_unknown_restarts(self):
        self.assertEqual(verdict({"user-restarts": ""})[0], set(boot.DESKTOP))

    def test_emulation_excuses_failed_user_units_only(self):
        failed, findings = verdict({"user-failed-units": "x.service loaded failed failed X"}, emulated=True)
        self.assertEqual((failed, len(findings)), (set(), 1))

    def test_findings_do_not_fail_the_test(self):
        failed, findings = verdict(
            {
                "graphics": "",
                "addresses": "[]",
                "sound-cards": "--- no soundcards ---",
                "input": "",
                "kernel-errors": "[1.0] broken",
            }
        )
        self.assertEqual(failed, set())
        self.assertEqual(len(findings), 5)

    def test_summary_names_result_and_facts(self):
        system = boot.summarise_system(boot.parse_sections(report_of(healthy())))
        checks, findings = boot.judge(system, GOOD_SCREEN, "uefi")
        result = {"verdict": "passed", "image": "a.iso", "firmware": "uefi", "secure_boot": False}
        result |= {"accelerator": "kvm", "seconds": 5, "timeout": 9, "guest_status": [], "system": system}
        summary = boot.write_summary({**result, "checks": checks, "findings": findings})
        for text in ("PASSED", "kvm", "10.0.2.15/24 (DHCP)", "llvmpipe", "BOOT_IMAGE=", "sda1", "AT Keyboard"):
            self.assertIn(text, summary)


class Screenshot(unittest.TestCase):
    def test_reads_ppm_and_writes_png(self):
        pixels = bytes(range(18))
        width, height, data = boot.read_ppm(b"P6\n3 2\n255\n" + pixels)
        self.assertEqual((width, height, data), (3, 2, pixels))
        png = boot.encode_png(width, height, data)
        self.assertEqual(struct.unpack(">II", png[16:24]), (3, 2))
        start = png.index(b"IDAT") + 4
        rows = zlib.decompress(png[start : start + struct.unpack(">I", png[start - 8 : start - 4])[0]])
        self.assertEqual(rows, b"\0" + pixels[:9] + b"\0" + pixels[9:])

    def test_rejects_unfinished_ppm(self):
        for data in (b"", b"P6\n3 2\n255\nabc", b"P5\n1 1\n255\na"):
            with self.assertRaises(ValueError):
                boot.read_ppm(data)

    def problem(self, pixels):
        return boot.describe_screen(100, 100, pixels)["problem"]

    def test_one_colour_is_blank(self):
        self.assertEqual(self.problem(bytes(30000)), "blank")
        self.assertEqual(self.problem(b"\x20\x40\x80" * 10000), "blank")
        # Almost black everywhere, with a mouse pointer.
        noise = random.Random(1)
        dark = bytes(noise.randrange(5) for _ in range(29700)) + b"\xff" * 300
        self.assertEqual(self.problem(dark), "blank")

    def test_full_text_console_is_no_desktop(self):
        self.assertIn("text console", self.problem(b"\0\0\0" * 8000 + b"\xaa\xaa\xaa" * 2000))

    def test_desktop_on_a_plain_background(self):
        noise = random.Random(1)
        panel = bytes(noise.randrange(256) for _ in range(1500))
        self.assertIsNone(self.problem(b"\x20\x40\x80" * 9500 + panel))


if __name__ == "__main__":
    unittest.main()
