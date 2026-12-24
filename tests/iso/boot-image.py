#!/usr/bin/env python3
"""Host side of tests/iso/boot-image.sh, which starts it. Not for direct use.

Runs QEMU, takes screenshots over QMP, waits for the report of
boot-image.guest.sh and judges it. Needs only the standard library.
"""

import argparse
import base64
import binascii
import collections
import hashlib
import json
import pathlib
import re
import signal
import socket
import struct
import subprocess
import sys
import time
import zlib

EXIT_PASSED = 0
EXIT_CHECK_FAILED = 1
EXIT_NO_REPORT = 7
EXIT_QEMU_FAILED = 8

# The contract with iso/build.sh. A difference is a finding, not a failure.
EXPECTED_USER = "nexus"
EXPECTED_OS_ID = "nexus"
# Games run as a normal user, so everybody must be able to open it.
NTSYNC_DEVICE = "character special file 666"
# The programs of the NEXUS session and the user services that run them.
DESKTOP = {
    "kwin_wayland": "plasma-kwin_wayland.service",
    **{
        f"nexus-{part}": f"nexus-{part}.service"
        for part in ("background", "panel", "dock", "launcher", "notifications")
    },
}

# A screen is no desktop when at least this share of it has one colour. With a
# plain background, the panel still covers about 5 percent.
BLANK_SHARE = 0.97
# A text console has at most 16 colours, however full it is. Smooth text and
# icons alone give a desktop far more than this.
MINIMUM_COLOURS = 64
# Colours this close in every channel count as the same.
COLOUR_TOLERANCE = 8


class ReportError(Exception):
    """The guest's report is incomplete or damaged."""


# --- Screenshots -------------------------------------------------------------


def read_ppm(data):
    """Returns (width, height, RGB bytes) of a binary PPM file."""
    match = re.match(rb"P6\s+(?:#[^\n]*\n\s*)*(\d+)\s+(\d+)\s+255\s", data)
    if not match:
        raise ValueError("not an 8-bit PPM picture")
    width, height = int(match[1]), int(match[2])
    pixels = data[match.end() :]
    if width == 0 or height == 0 or len(pixels) != width * height * 3:
        raise ValueError("the PPM picture is incomplete")
    return width, height, pixels


def encode_png(width, height, pixels):
    def chunk(kind, body):
        checksum = zlib.crc32(kind + body)
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", checksum)

    stride = width * 3
    # Every row starts with its filter type, 0 for none.
    rows = b"".join(b"\0" + pixels[y * stride : (y + 1) * stride] for y in range(height))
    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(rows, 6))
        + chunk(b"IEND", b"")
    )


def describe_screen(width, height, pixels):
    """Measures how much of a screen has the same colour."""
    counts = collections.Counter(zip(pixels[0::3], pixels[1::3], pixels[2::3]))
    main = counts.most_common(1)[0][0]
    near = sum(
        count
        for colour, count in counts.items()
        if all(abs(a - b) <= COLOUR_TOLERANCE for a, b in zip(colour, main))
    )
    share = near / (width * height)
    problem = None
    if share >= BLANK_SHARE:
        problem = "blank"
    elif len(counts) < MINIMUM_COLOURS:
        problem = "text console or other plain screen"
    return {
        "width": width,
        "height": height,
        "colours": len(counts),
        "main_colour": "#%02x%02x%02x" % main,
        "main_colour_share": round(share, 4),
        "problem": problem,
    }


# --- Report from the guest ---------------------------------------------------


def status_lines(text):
    return re.findall(r"^@nexus status (.*)$", text, re.MULTILINE)


def decode_report(text):
    """Returns the report from the second serial port, or None if unfinished."""
    end = re.search(r"^@nexus end ([0-9a-f]{64})$", text, re.MULTILINE)
    if not end:
        return None
    body = text[: end.start()].rpartition("@nexus begin\n")
    if not body[1]:
        raise ReportError("the report has no beginning")
    try:
        report = base64.b64decode("".join(body[2].split()), validate=True)
    except binascii.Error as error:
        raise ReportError(f"the report is damaged: {error}") from error
    if hashlib.sha256(report).hexdigest() != end[1]:
        raise ReportError("the report does not match its checksum")
    return report.decode("utf-8", "replace")


def parse_sections(report):
    """Returns {name: {"out": str, "err": str, "status": int}}."""
    sections, name, out, err = {}, None, [], []
    # Not splitlines(), which also splits at control characters.
    for line in report.split("\n"):
        if line.startswith("@@end ") and name is not None:
            sections[name] = {
                "out": "\n".join(out),
                "err": "\n".join(err),
                "status": int(line[6:]),
            }
            name = None
        elif line.startswith("@@ "):
            name, out, err = line[3:], [], []
        elif line.startswith("|"):
            out.append(line[1:])
        elif line.startswith("!"):
            err.append(line[1:])
    return sections


def key_values(text):
    return dict(line.split("=", 1) for line in text.splitlines() if "=" in line)


def key_value_blocks(text):
    return [key_values(block) for block in re.split(r"\n\s*\n", text) if "=" in block]


def json_or(text, default):
    try:
        return json.loads(text)
    except ValueError:
        return default


def lines(text):
    return [line for line in text.splitlines() if line.strip()]


def desktop_history(samples, uid):
    """Process IDs of the desktop's programs that the user had in each sample.

    A child of a process with the same name is a fork that has not started its
    own program yet, not a second instance.
    """
    history = {name: [] for name in (*DESKTOP, "plasmashell")}
    if not uid:
        return history
    for block in re.split(r"^sample .*$", samples, flags=re.MULTILINE)[1:]:
        found = {name: {} for name in history}
        for line in lines(block):
            name, pid, parent, owner = line.split()
            if owner == uid and name in found:
                found[name][pid] = parent
        for name, processes in found.items():
            history[name].append(
                sorted(int(pid) for pid, parent in processes.items() if parent not in processes)
            )
    return history


def pick_session(sessions):
    """The session of a person at the screen. Greeters and managers are not."""
    people = [s for s in sessions if s.get("Class", "").startswith("user")]
    people.sort(key=lambda s: (s.get("Active") == "yes", s.get("Seat") == "seat0"), reverse=True)
    return people[0] if people else {}


def parse_input_devices(text):
    return re.findall(r'^N: Name="(.*)"$', text, re.MULTILINE)


def parse_sound_cards(text):
    return re.findall(r"^\s*\d+ \[\S+\s*\]: (.*)$", text, re.MULTILINE)


def parse_addresses(interfaces):
    result = []
    for interface in interfaces:
        if interface.get("ifname") == "lo":
            continue
        ipv4 = [a for a in interface.get("addr_info", []) if a.get("family") == "inet"]
        result.append(
            {
                "name": interface.get("ifname"),
                "state": interface.get("operstate"),
                "ipv4": [f"{a.get('local')}/{a.get('prefixlen')}" for a in ipv4],
                "dhcp": any(a.get("dynamic") for a in ipv4),
            }
        )
    return result


def flatten_storage(devices):
    result = []
    for device in devices:
        fields = ("name", "type", "size", "fstype", "label", "mountpoints")
        result.append({field: device.get(field) for field in fields})
        result += flatten_storage(device.get("children", []))
    return result


def summarise_system(sections):
    """Turns the sections into the facts that go into result.json."""

    def out(name):
        return sections.get(name, {}).get("out", "")

    sessions = key_value_blocks(out("sessions"))
    session = pick_session(sessions)
    os_release = {k: v.strip("\"'") for k, v in key_values(out("os-release")).items()}
    firmware = lines(out("firmware")) or ["unknown"]
    kwin = json_or(out("kwin-support"), {}).get("data") or [""]
    renderer = re.search(r"^OpenGL renderer string: *(.*)$", str(kwin[0]), re.MULTILINE)
    return {
        "report_reason": out("collector").strip(),
        "system_state": out("system-state").strip(),
        "failed_units": [line.split()[0] for line in lines(out("failed-units"))],
        "waiting_jobs": lines(out("jobs")),
        "session": session,
        "other_sessions": [s for s in sessions if s is not session],
        "display_manager": key_values(out("display-manager")),
        "desktop_processes": desktop_history(out("samples"), session.get("User")),
        "user_services": key_value_blocks(out("user-restarts")),
        "user_failed_units": [line.split()[0] for line in lines(out("user-failed-units"))],
        "crashes": lines(out("crashes")),
        "os_release": os_release,
        "hostname": out("hostname").strip(),
        "kernel": out("kernel").strip(),
        "cmdline": out("cmdline").strip(),
        "firmware": firmware[0],
        "secure_boot": "secure_boot=1" in firmware,
        "systemd": (lines(out("systemd-version")) or [""])[0],
        "virtualization": out("virtualization").strip(),
        "boot_time": (lines(out("boot-time")) or [""])[0],
        "graphics": lines(out("graphics")),
        "opengl_renderer": renderer[1] if renderer else None,
        "network": parse_addresses(json_or(out("addresses"), [])),
        "sound_cards": parse_sound_cards(out("sound-cards")),
        "input_devices": parse_input_devices(out("input")),
        "storage": flatten_storage(json_or(out("storage"), {}).get("blockdevices", [])),
        "foreign_architectures": lines(out("architectures")),
        "ntsync": out("ntsync").strip(),
        "kernel_errors": lines(out("kernel-errors")),
        "journal_errors": lines(out("journal-errors")),
    }


# --- Verdict -----------------------------------------------------------------


def judge(system, screen, firmware, secure_boot=False, emulated=False):
    """Returns (checks, findings). One failed check fails the test.

    Plasma gives its services 40 to 90 seconds to start. An emulated CPU can be
    too slow for that, so failed user units are only a finding there.
    """
    checks, findings = [], []

    def check(name, passed, detail):
        checks.append({"name": name, "passed": bool(passed), "detail": detail})

    booted = system["firmware"] + (" with Secure Boot" if system["secure_boot"] else "")
    check(
        "firmware",
        system["firmware"] == firmware and (system["secure_boot"] or not secure_boot),
        f"booted through {booted}",
    )

    failed = system["failed_units"]
    check("system units", not failed, "failed: " + ", ".join(failed) if failed else "none failed")
    detail = f"systemctl is-system-running: {system['system_state'] or 'no answer'}"
    if system["waiting_jobs"]:
        detail += ", waiting: " + "; ".join(system["waiting_jobs"])
    check("system started", system["system_state"] == "running", detail)

    session = system["session"]
    if session:
        detail = "user {}, type {}, active {}, seat {}".format(
            *(session.get(key) or "none" for key in ("Name", "Type", "Active", "Seat"))
        )
    else:
        detail = "no user session"
    check("Wayland session", session.get("Type") == "wayland" and session.get("Active") == "yes", detail)

    services = {s.get("Id"): s for s in system["user_services"]}
    for name, unit in DESKTOP.items():
        history = system["desktop_processes"][name]
        seen = sorted({pid for sample in history for pid in sample})
        service = services.get(unit, {})
        restarts = service.get("NRestarts", "unknown")
        first = next((i for i, sample in enumerate(history) if sample), None)
        gaps = first is not None and any(not sample for sample in history[first:])
        if not history or not history[-1]:
            detail = "not running" + (f", earlier process IDs {seen}" if seen else "")
            passed = False
        else:
            passed = len(seen) == 1 and not gaps and restarts == "0" and service.get("ActiveState") == "active"
            detail = f"process IDs {seen} in {len(history) - first} samples, {restarts} restarts"
        check(name, passed, detail)

    seen = sorted({pid for sample in system["desktop_processes"]["plasmashell"] for pid in sample})
    check("NEXUS shell only", not seen, f"plasmashell ran too: {seen}" if seen else "plasmashell never ran")
    check("stable desktop", system["report_reason"].startswith("desktop up"), system["report_reason"] or "no answer")
    failed = system["user_failed_units"]
    if failed and emulated:
        findings.append("failed user units: " + ", ".join(failed))
    else:
        check("user units", not failed, "failed: " + ", ".join(failed) if failed else "none failed")
    crashes = system["crashes"]
    check("crashes", not crashes, f"{len(crashes)} records, first: {crashes[0]}" if crashes else "none")
    check("NEXUS OS", system["os_release"].get("ID") == EXPECTED_OS_ID, f"ID={system['os_release'].get('ID')}")

    foreign = system["foreign_architectures"]
    check("i386 enabled", foreign == ["i386"], ", ".join(foreign) or "no foreign architecture")
    check("ntsync loaded", system["ntsync"] == NTSYNC_DEVICE, system["ntsync"] or "no /dev/ntsync")

    if screen:
        detail = "{width}x{height}, {colours} colours, {share:.1%} of it is {main_colour}".format(
            share=screen["main_colour_share"], **screen
        )
        if screen["problem"]:
            detail = f"{screen['problem']}: {detail}"
        check("screen", not screen["problem"], detail)
    else:
        check("screen", False, "no screenshot")

    if session and session.get("Name") != EXPECTED_USER:
        findings.append(f"the session user is {session.get('Name')}, not {EXPECTED_USER}")
    if not any("driver=" in line for line in system["graphics"]):
        findings.append("no graphics driver is bound")
    if not any(interface["dhcp"] for interface in system["network"]):
        findings.append("no network interface has a DHCP address")
    if not system["sound_cards"]:
        findings.append("no sound card")
    if not system["input_devices"]:
        findings.append("no input devices")
    if system["kernel_errors"]:
        findings.append(f"{len(system['kernel_errors'])} kernel errors, first: {system['kernel_errors'][0]}")
    if system["journal_errors"]:
        findings.append(f"{len(system['journal_errors'])} journal lines of priority error or worse")
    return checks, findings


def write_summary(result):
    system = result.get("system")
    text = [
        f"NEXUS OS boot test: {result['verdict'].upper()}",
        f"Image:       {result['image']}",
        f"Firmware:    {result['firmware']}" + (", Secure Boot required" if result["secure_boot"] else ""),
        f"Accelerator: {result['accelerator']}",
        f"Duration:    {result['seconds']} of at most {result['timeout']} seconds",
    ]
    if result.get("error"):
        text += ["", f"Error: {result['error']}"]
        text += [f"  last guest status: {line}" for line in result["guest_status"][-1:]]
        text += [f"  last screen: {result['last_screen']}"] if result.get("last_screen") else []
    if result["checks"]:
        text += ["", "Checks"]
        text += [f"  {'PASS' if c['passed'] else 'FAIL'}  {c['name']}: {c['detail']}" for c in result["checks"]]
        text += ["", "Findings, reported only"]
        text += [f"  - {finding}" for finding in result["findings"]] or ["  none"]
    if system:
        network = [
            f"{i['name']} {i['state']} {' '.join(i['ipv4']) or 'no IPv4 address'}{' (DHCP)' if i['dhcp'] else ''}"
            for i in system["network"]
        ]
        storage = [
            f"{d['name']} {d['type']} {d['size']} {d['fstype'] or '-'} {d['label'] or '-'}" for d in system["storage"]
        ]
        facts = {
            "System": f"{system['os_release'].get('PRETTY_NAME')}, host name {system['hostname']}",
            "Kernel": f"{system['kernel']}, {system['systemd']}",
            "Command line": system["cmdline"],
            "Boot": system["boot_time"],
            "Report": system["report_reason"],
            "Graphics": "; ".join([*system["graphics"], f"OpenGL {system['opengl_renderer'] or 'unknown'}"]),
            "Network": "; ".join(network),
            "Sound": "; ".join(system["sound_cards"]),
            "Input": "; ".join(system["input_devices"]),
            "Storage": "; ".join(storage),
        }
        text += ["", "Guest"] + [f"  {name}: {value or 'none'}" for name, value in facts.items()]
        for title, key in (("Crash records", "crashes"), ("Kernel errors", "kernel_errors")):
            if system[key]:
                text += ["", title] + [f"  {line}" for line in system[key][:30]]
    return "\n".join(text) + "\n"


# --- Virtual machine ---------------------------------------------------------


class Qmp:
    """Minimal client for the QEMU machine protocol."""

    def __init__(self, path, process):
        deadline = time.monotonic() + 30
        while True:
            self.socket = socket.socket(socket.AF_UNIX)
            try:
                self.socket.connect(path)
                break
            except OSError as error:
                self.socket.close()
                if process.poll() is not None or time.monotonic() > deadline:
                    raise ConnectionError("QEMU did not start") from error
                time.sleep(0.2)
        self.socket.settimeout(60)
        self.stream = self.socket.makefile("rw", encoding="utf-8")
        self.stream.readline()
        self.command("qmp_capabilities")

    def command(self, name, **arguments):
        self.stream.write(json.dumps({"execute": name, "arguments": arguments}) + "\n")
        self.stream.flush()
        while True:
            try:
                line = self.stream.readline()
            except TimeoutError as error:
                raise ConnectionError(f"QEMU did not answer {name}") from error
            if not line:
                raise ConnectionError("QEMU closed the connection")
            answer = json.loads(line)
            if "error" in answer:
                raise RuntimeError(f"{name}: {answer['error'].get('desc')}")
            if "return" in answer:
                return answer["return"]


class Screen:
    """Takes screenshots and keeps those that show something new."""

    def __init__(self, qmp, output, scratch):
        self.qmp = qmp
        self.folder = output / "screens"
        self.folder.mkdir(exist_ok=True)
        self.scratch = scratch
        self.seen = set()

    def capture(self):
        self.qmp.command("screendump", filename=str(self.scratch))
        return read_ppm(self.scratch.read_bytes())

    def save_new(self, seconds):
        """The display can be between two modes, so errors are not fatal."""
        try:
            picture = self.capture()
        except (RuntimeError, ValueError, OSError) as error:
            if isinstance(error, ConnectionError):
                raise
            return
        digest = hashlib.sha256(picture[2]).digest()
        if digest not in self.seen:
            self.seen.add(digest)
            (self.folder / f"{seconds:05d}s.png").write_bytes(encode_png(*picture))

    def final(self, path, attempts, pause):
        """The desktop, awake: screen savers may have started meanwhile."""
        result = None
        for attempt in range(attempts):
            position = 16000 + 500 * attempt
            for axis in ("x", "y"):
                event = {"type": "abs", "data": {"axis": axis, "value": position}}
                self.qmp.command("input-send-event", events=[event])
            time.sleep(pause)
            try:
                picture = self.capture()
            except (RuntimeError, ValueError):
                continue
            path.write_bytes(encode_png(*picture))
            result = describe_screen(*picture)
            if not result["problem"]:
                break
        return result


def read_text(path):
    try:
        # Reading as text would translate carriage returns to line ends.
        return path.read_bytes().decode("utf-8", "replace")
    except FileNotFoundError:
        return ""


def watch(options, process, result, started):
    """Follows the guest until its report arrives. Returns the exit code."""
    output = options.output
    guest_log = output / "guest.log"
    qmp = Qmp(options.socket, process)
    screen = Screen(qmp, output, pathlib.Path(options.socket).with_name("screen.ppm"))
    shown = 0
    next_picture = 0.0
    while True:
        elapsed = time.monotonic() - started
        if elapsed >= next_picture:
            screen.save_new(int(elapsed))
            # Often at first, then less, so that a long boot gives few files.
            next_picture = elapsed + max(5, elapsed * 0.08)

        text = read_text(guest_log)
        result["guest_status"] = status_lines(text)
        for line in result["guest_status"][shown:]:
            print(f"[guest {int(elapsed)}s] {line}", flush=True)
        shown = len(result["guest_status"])

        report = decode_report(text)
        if report is not None:
            break
        if process.poll() is not None:
            raise ConnectionError("QEMU ended")
        if elapsed > options.timeout:
            screen.save_new(int(elapsed))
            raise TimeoutError(f"no report from the guest within {options.timeout} seconds")
        time.sleep(1)

    (output / "evidence.txt").write_text(report, encoding="utf-8")
    pause = 3 if options.accelerator == "kvm" else 20
    picture = screen.final(output / "desktop.png", 5, pause)
    system = summarise_system(parse_sections(report))
    result["system"], result["screen"] = system, picture
    result["checks"], result["findings"] = judge(
        system, picture, options.firmware, options.secure_boot, emulated=options.accelerator != "kvm"
    )
    try:
        qmp.command("quit")
    except (ConnectionError, OSError):
        pass
    return EXIT_PASSED if all(c["passed"] for c in result["checks"]) else EXIT_CHECK_FAILED


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=pathlib.Path, required=True)
    parser.add_argument("--firmware", required=True)
    parser.add_argument("--secure-boot", type=lambda value: value == "1", required=True)
    parser.add_argument("--accelerator", required=True)
    parser.add_argument("--image", required=True)
    parser.add_argument("--timeout", type=int, required=True)
    parser.add_argument("--socket", required=True)
    parser.add_argument("qemu", nargs="+")
    options = parser.parse_args()

    result = {
        "verdict": "error",
        "image": options.image,
        "firmware": options.firmware,
        "secure_boot": options.secure_boot,
        "accelerator": options.accelerator,
        "timeout": options.timeout,
        "checks": [],
        "findings": [],
        "guest_status": [],
    }
    # Ends QEMU too when CI or a user stops the test.
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(128 + signal.SIGTERM))
    started = time.monotonic()
    with open(options.output / "qemu.log", "wb") as log:
        process = subprocess.Popen(options.qemu, stdin=subprocess.DEVNULL, stdout=log, stderr=log)
        try:
            code = watch(options, process, result, started)
            result["verdict"] = "passed" if code == EXIT_PASSED else "failed"
        except (TimeoutError, ReportError) as error:
            code, result["error"] = EXIT_NO_REPORT, str(error)
        except (ConnectionError, RuntimeError, OSError) as error:
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                pass
            # With -no-reboot, QEMU ends normally when the guest restarts.
            if process.poll() == 0:
                code, result["error"] = EXIT_NO_REPORT, "the guest restarted or shut down before its report"
            else:
                detail = read_text(options.output / "qemu.log").strip()
                code, result["error"] = EXIT_QEMU_FAILED, f"{error}. {detail}"
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=15)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()

    result["exit_code"] = code
    # A boot that stops before systemd leaves its only trace on the screen.
    pictures = sorted((options.output / "screens").glob("*.png"))
    result["last_screen"] = f"screens/{pictures[-1].name}" if pictures else None
    result["seconds"] = int(time.monotonic() - started)
    (options.output / "result.json").write_text(
        json.dumps(result, indent=2, ensure_ascii=False) + "\n", encoding="utf-8"
    )
    summary = write_summary(result)
    (options.output / "summary.txt").write_text(summary, encoding="utf-8")
    print(summary, end="")
    return code


if __name__ == "__main__":
    sys.exit(main())
