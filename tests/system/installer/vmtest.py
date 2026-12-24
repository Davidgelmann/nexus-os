#!/usr/bin/env python3
"""Installs in virtual machines and checks that the result boots.

Runs inside the container that run.sh starts. For each scenario it creates a
fresh disk image, boots the live image, lets guest/driver.py operate the
installer, then boots the disk without any other media and checks the report
that guest/report.sh writes to the serial port.

The only disks are image files that this program creates below --work.
"""

import argparse
import base64
import concurrent.futures
import json
import os
import re
import shutil
import socket
import stat
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
OVMF = Path("/usr/share/OVMF")
# The keys of guest/driver.py's passphrase "crazy horse-42" on a German keyboard,
# by their names on a US one. The machine only knows keys, not letters.
PASSPHRASE_KEYS = [*"cra", "y", "z", "spc", *"horse", "slash", *"42"]
GIB = 1024**3

# firmware: bios, uefi or secure. disk: blank or other (another system on it).
SCENARIOS = {
    "uefi-erase": {"firmware": "uefi", "disk": "blank"},
    "bios-erase": {"firmware": "bios", "disk": "blank"},
    "uefi-encrypted": {"firmware": "uefi", "disk": "blank"},
    "dual-boot": {"firmware": "uefi", "disk": "other"},
    "cancel-before-confirm": {"firmware": "uefi", "disk": "other"},
}


class TestFailure(Exception):
    pass


def require_image_file(path):
    """Stops unless path is an ordinary file or does not exist yet."""
    path = Path(path)
    if path.is_symlink() or str(path.resolve()).startswith("/dev/"):
        raise SystemExit(f"[error] {path} is not an ordinary image file")
    if path.exists() and not stat.S_ISREG(path.stat().st_mode):
        raise SystemExit(f"[error] {path} is a device or folder, not an image file")
    return path


def unit_credentials(command, script=None, environment=""):
    """Hands systemd a unit through the virtual firmware tables, so nothing has
    to be added to the image under test."""
    if script:
        encoded = base64.b64encode(script.encode()).decode()
        command = f"/bin/sh -c 'echo {encoded} | base64 -d >/run/nexus-test.sh; exec sh /run/nexus-test.sh'"
    unit = (
        "[Unit]\nDescription=NEXUS installer test\n"
        f"[Service]\n{environment}ExecStart={command}\nTimeoutStopSec=5\n"
    )
    dropin = "[Unit]\nWants=nexus-test.service\n"
    arguments = []
    for name, text in (
        ("systemd.extra-unit.nexus-test.service", unit),
        ("systemd.unit-dropin.multi-user.target", dropin),
    ):
        value = base64.b64encode(text.encode()).decode()
        arguments += ["-smbios", f"type=11,value=io.systemd.credential.binary:{name}={value}"]
    return arguments


class Machine:
    """One run of a virtual machine, from power on to power off."""

    def __init__(self, folder, name, firmware, disk, extra):
        self.name = name
        self.folder = folder
        self.serial = folder / f"{name}-serial.log"
        self.messages = folder / f"{name}-test.log"
        for file in (self.serial, self.messages):
            file.unlink(missing_ok=True)
        self.monitor = folder / f"{name}.qmp"
        self.monitor.unlink(missing_ok=True)
        accelerator = "kvm" if os.access("/dev/kvm", os.W_OK) else "tcg,thread=multi"
        command = [
            "qemu-system-x86_64", "-accel", accelerator, "-cpu", "max", "-smp", "2", "-m", "4096",
            "-machine", "q35,smm=on" if firmware == "secure" else "q35",
            "-display", "none", "-vga", "std", "-nic", "none", "-no-reboot",
            # The first port belongs to the system, the second one to the tests.
            "-serial", f"file:{self.serial}", "-serial", f"file:{self.messages}",
            "-qmp", f"unix:{self.monitor},server=on,wait=off",
            "-drive", f"if=virtio,format=qcow2,file={require_image_file(disk)},cache=unsafe,discard=unmap",
        ]  # fmt: skip
        if firmware != "bios":
            code = "OVMF_CODE_4M.secboot.fd" if firmware == "secure" else "OVMF_CODE_4M.fd"
            variables = folder / f"firmware-variables-{firmware}.fd"
            if not variables.exists():
                source = "OVMF_VARS_4M.ms.fd" if firmware == "secure" else "OVMF_VARS_4M.fd"
                shutil.copyfile(OVMF / source, variables)
            if firmware == "secure":
                command += ["-global", "driver=cfi.pflash01,property=secure,value=on"]
            command += [
                "-drive", f"if=pflash,format=raw,readonly=on,file={OVMF / code}",
                "-drive", f"if=pflash,format=raw,file={variables}",
            ]  # fmt: skip
        command += extra
        (folder / f"{name}-command.json").write_text(json.dumps(command, indent=1))
        self.log = open(folder / f"{name}-qemu.log", "wb")
        self.process = subprocess.Popen(command, stdout=self.log, stderr=self.log)
        self.connection = None

    def output(self):
        files = [file for file in (self.serial, self.messages) if file.exists()]
        return "".join(file.read_text(errors="replace") for file in files)

    def qmp(self, execute, **arguments):
        if self.connection is None:
            link = socket.socket(socket.AF_UNIX)
            link.connect(str(self.monitor))
            self.connection = link.makefile("rw")
            self.connection.readline()
            self.qmp("qmp_capabilities")
        self.connection.write(json.dumps({"execute": execute, "arguments": arguments}) + "\n")
        self.connection.flush()
        while True:
            answer = json.loads(self.connection.readline())
            if "error" in answer:
                raise TestFailure(f"QEMU refuses {execute}: {answer['error']}")
            if "return" in answer:
                return answer["return"]

    def press(self, *keys):
        for key in keys:
            self.qmp("send-key", keys=[{"type": "qcode", "data": key}])
            time.sleep(0.3)

    def picture(self, name):
        self.qmp("screendump", filename=str(self.folder / f"{name}.png"), format="png")

    def wait_for(self, pattern, timeout):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            if re.search(pattern, self.output()):
                return
            if self.process.poll() is not None:
                raise TestFailure(f"{self.name}: switched off before {pattern!r} appeared")
            time.sleep(1)
        self.stop(f"{self.name}-timeout")
        raise TestFailure(f"{self.name}: no {pattern!r} within {timeout} s")

    def wait_for_exit(self, timeout):
        try:
            self.process.wait(timeout)
        except subprocess.TimeoutExpired:
            self.stop(f"{self.name}-timeout")
            raise TestFailure(f"{self.name}: still running after {timeout} s") from None
        self.close()

    def stop(self, name):
        try:
            self.picture(name)
        except (OSError, TestFailure, ValueError):
            pass
        self.process.kill()
        self.process.wait()
        self.close()

    def close(self):
        if self.connection:
            self.connection.close()
            self.connection = None
        self.log.close()


def create_disk(work, folder, kind):
    disk = require_image_file(folder / "disk.qcow2")
    disk.unlink(missing_ok=True)
    command = ["qemu-img", "create", "-q", "-f", "qcow2"]
    if kind == "other":
        command += ["-F", "raw", "-b", str(require_image_file(work / "other.raw")), str(disk)]
    else:
        command += [str(disk), str(32 * GIB)]
    subprocess.run(command, check=True)
    return disk


def extract_boot_files(iso, folder):
    """Takes the kernel, initial RAM disk and shim out of the live image. QEMU
    starts them directly, which allows extra kernel options."""
    folder.mkdir(parents=True, exist_ok=True)
    listing = subprocess.run(
        ["xorriso", "-osirrox", "on", "-indev", str(iso), "-find", "/casper", "-type", "f"],
        check=True, capture_output=True, text=True,
    ).stdout  # fmt: skip
    names = [line.strip("'") for line in listing.splitlines()]
    result = {}
    for kind in ("vmlinuz", "initrd"):
        source = next((name for name in names if Path(name).name.startswith(kind)), None)
        if source is None:
            raise SystemExit(f"[error] {iso} has no /casper/{kind}")
        target = folder / kind
        target.unlink(missing_ok=True)
        subprocess.run(
            ["xorriso", "-osirrox", "on", "-indev", str(iso), "-extract", source, str(target)],
            check=True, capture_output=True,
        )  # fmt: skip
        result[kind] = target
    return result


def install(options, folder, name, config, disk):
    boot = extract_boot_files(options.iso, folder / "boot")
    script = (
        "mkdir -p /run/nexus-tools; modprobe isofs; "
        "for d in /dev/sr*; do mount -o ro $d /run/nexus-tools && "
        "[ -e /run/nexus-tools/start.sh ] && break; umount /run/nexus-tools; done; "
        "exec bash /run/nexus-tools/start.sh"
    )
    extra = [
        "-kernel", str(boot["vmlinuz"]), "-initrd", str(boot["initrd"]),
        "-append", "boot=casper noprompt console=ttyS0 systemd.unit=multi-user.target",
        "-cdrom", str(options.iso),
        "-drive", f"if=none,id=tools,media=cdrom,readonly=on,file={options.work / 'tools.iso'}",
        "-device", "ide-cd,drive=tools,bus=ide.3",
        "-device", "virtio-serial",
        "-chardev", f"file,id=results,path={folder / 'results.tar.gz'}",
        "-device", "virtserialport,chardev=results,name=nexus.results",
        *unit_credentials("", script, f"Environment=SCENARIO={name}\n"),
    ]  # fmt: skip
    machine = Machine(folder, "install", config["firmware"], disk, extra)
    machine.wait_for(r"TEST-START", 900)
    machine.wait_for_exit(5400)
    unpack_results(folder)
    output = machine.output()
    if "TEST-PASS" not in output:
        reason = re.search(r"TEST-FAIL (.*)", output)
        raise TestFailure("install: " + (reason.group(1) if reason else "no result from the driver"))


def unpack_results(folder):
    results = folder / "results"
    shutil.rmtree(results, ignore_errors=True)
    results.mkdir()
    subprocess.run(["tar", "-C", str(results), "-xzf", str(folder / "results.tar.gz")], check=False)
    for picture in results.glob("*.xwd"):
        subprocess.run(["convert", f"xwd:{picture}", str(picture.with_suffix(".png"))], check=False)
        picture.unlink()


def boot_and_report(folder, name, firmware, disk, passphrase=False, menu_entry=0):
    """Boots the disk alone. Returns the report as a dictionary of texts."""
    extra = unit_credentials("", (HERE / "guest/report.sh").read_text())
    machine = Machine(folder, name, firmware, disk, extra)
    if passphrase:
        machine.wait_for(r"Enter passphrase for", 180)
        time.sleep(2)
        machine.picture(f"{name}-passphrase")
        machine.press(*PASSPHRASE_KEYS, "ret")
    if menu_entry:
        # Any key stops the countdown of the menu, and "up" keeps the first entry.
        machine.wait_for(r"BdsDxe: starting Boot", 180)
        for _ in range(20):
            machine.press("up")
            time.sleep(0.7)
        machine.picture(f"{name}-menu")
        machine.press(*["down"] * menu_entry, "ret")
    machine.wait_for(r"@@END", 1200)
    machine.wait_for_exit(180)
    text = machine.output().replace("\r", "").split("@@BEGIN", 1)[1].split("@@END")[0]
    report = {}
    for part in text.split("\n@@")[1:]:
        title, _, body = part.partition("\n")
        report[title.strip()] = body.strip()
    (folder / f"{name}-report.json").write_text(json.dumps(report, indent=1))
    return report


class Checks:
    def __init__(self):
        self.failed = []
        self.lines = []

    def expect(self, title, passed, found=""):
        self.lines.append(f"{'ok  ' if passed else 'FAIL'} {title}" + ("" if passed else f": {found}"))
        if not passed:
            self.failed.append(title)


def check_installed(name, config, report):
    checks = Checks()
    mounts = {line.split()[0]: line.split() for line in report["mounts"].splitlines()}
    root = mounts.get("/", ["", "", "", ""])
    home = mounts.get("/home", ["", "", "", ""])
    encrypted = name == "uefi-encrypted"

    expected = "bios" if config["firmware"] == "bios" else "uefi"
    checks.expect(f"started with {expected} firmware", report["firmware"] == expected, report["firmware"])
    state, _, units = report["state"].partition("\n")
    checks.expect("no failed services", state == "running" and not units, report["state"])
    checks.expect("root is Btrfs", root[2] == "btrfs", root)
    checks.expect("root is subvolume @", "subvol=/@" in root[3].split(","), root)
    checks.expect("/home is subvolume @home", "subvol=/@home" in home[3].split(","), home)
    checks.expect("/boot is part of the root", "/boot" not in mounts, mounts.get("/boot"))
    checks.expect("rootflags=subvol=@ is set", "rootflags=subvol=@" in report["cmdline"], report["cmdline"])
    checks.expect("fstab names subvol=@", re.search(r"subvol=/?@[ ,]", report["fstab"]), report["fstab"])
    if expected == "uefi":
        checks.expect("EFI partition at /boot/efi", "/boot/efi" in mounts, list(mounts))
        folders = report["efi"].splitlines()
        checks.expect("a GRUB update stays in EFI/ubuntu", "ubuntu" in folders and "nexus" not in folders, report["efi"])
    checks.expect("root is encrypted" if encrypted else "root is not encrypted",
                  ("/dev/mapper/" in root[1]) == encrypted, root)  # fmt: skip
    if encrypted:
        for line in report["boot"].splitlines():
            mode, owner, _, path = line.split(maxsplit=3)
            if "vmlinuz" not in path:
                checks.expect(f"{path} is private", owner == "root" and mode.endswith("00"), line)
    checks.expect("user has sudo", "(sudo)" in report["user"], report["user"])
    checks.expect("host name is set", report["hostname"] == "nexus-vm", report["hostname"])
    checks.expect("root has no password", re.search(r"^root [*!]", report["shadow"], re.M), report["shadow"])
    checks.expect("machine has an own ID", re.fullmatch(r"[0-9a-f]{32}", report["machineid"]), report["machineid"])
    installed = [line.split()[0] for line in report["packages"].splitlines() if line.endswith("ok installed")]
    for package in ("nexus-installer", "calamares", "casper"):
        checks.expect(f"{package} is removed", package not in installed, installed)
    for package in ("grub-pc-bin", "grub-efi-amd64-signed", "shim-signed"):
        checks.expect(f"{package} is kept", package in installed, installed)
    titles = report["grubmenu"].splitlines()
    checks.expect("the boot menu says NEXUS OS", titles and titles[0].startswith("NEXUS OS"), titles)
    checks.expect("package database is consistent", not report["dpkg"], report["dpkg"])
    checks.expect("APT uses the network archive", "archive.ubuntu.com" in report["apt"] and "cdrom" not in report["apt"],
                  report["apt"])  # fmt: skip
    return checks


def check_other(report):
    checks = Checks()
    checks.expect("the other system starts", report["os"] == "Other Linux 1.0", report["os"])
    checks.expect("its data is unchanged", "blob: OK" in report["data"], report["data"])
    return checks


def same_content(disk, original):
    result = subprocess.run(
        ["qemu-img", "compare", "-f", "qcow2", "-F", "raw", str(disk), str(original)],
        capture_output=True, text=True, check=False,
    )  # fmt: skip
    return result.returncode == 0, result.stdout + result.stderr


def run_scenario(options, name):
    config = SCENARIOS[name]
    folder = options.work / "results" / name
    if not options.boot_only:
        shutil.rmtree(folder, ignore_errors=True)
        folder.mkdir(parents=True)
        disk = create_disk(options.work, folder, config["disk"])
        started = time.monotonic()
        install(options, folder, name, config, disk)
        print(f"[info] {name}: installer finished after {(time.monotonic() - started) / 60:.0f} min", flush=True)
    disk = require_image_file(folder / "disk.qcow2")

    if name == "cancel-before-confirm":
        checks = Checks()
        same, message = same_content(disk, options.work / "other.raw")
        checks.expect("the disk is byte-identical", same, message)
        return checks

    report = boot_and_report(folder, "first-boot", config["firmware"], disk, passphrase=name == "uefi-encrypted")
    checks = check_installed(name, config, report)
    if name == "uefi-erase":
        # The first start ran a GRUB update at its end.
        again = boot_and_report(folder, "second-boot", config["firmware"], disk)
        checks.expect("starts again after a GRUB update", "/boot/efi" in again["mounts"], again["mounts"])
        # Fresh firmware with Microsoft's keys and no boot entry, as if the disk
        # had moved to another computer. It starts shim from the fallback path.
        secure = boot_and_report(folder, "secure-boot", "secure", disk)
        checks.expect("starts with Secure Boot on", "SecureBoot enabled" in secure["secureboot"], secure["secureboot"])
    if name == "dual-boot":
        entries = report["grubmenu"].splitlines()
        index = next((i for i, entry in enumerate(entries) if "Other Linux" in entry), None)
        checks.expect("the boot menu lists the other system", index is not None, entries)
        if index is not None:
            other = check_other(boot_and_report(folder, "other-boot", config["firmware"], disk, menu_entry=index))
            checks.failed += other.failed
            checks.lines += other.lines
    return checks


def run_and_print(options, name):
    try:
        checks = run_scenario(options, name)
    except TestFailure as error:
        checks = Checks()
        checks.expect("scenario ran to its end", False, error)
    text = "\n".join(f"      {line}" for line in checks.lines)
    print(f"{'FAIL' if checks.failed else 'PASS'}  {name}\n{text}", flush=True)
    (options.work / "results" / f"{name}.txt").write_text(text + "\n")
    return not checks.failed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--iso", type=Path, required=True)
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--boot-only", action="store_true", help="check disks of an earlier run again")
    parser.add_argument("scenarios", nargs="+", choices=SCENARIOS)
    options = parser.parse_args()
    options.work = options.work.resolve()
    (options.work / "results").mkdir(exist_ok=True)
    for path in (options.iso, options.work / "tools.iso", options.work / "other.raw"):
        require_image_file(path)
    with concurrent.futures.ThreadPoolExecutor(options.jobs) as pool:
        passed = list(pool.map(lambda name: run_and_print(options, name), options.scenarios))
    return 0 if all(passed) else 1


if __name__ == "__main__":
    sys.exit(main())
