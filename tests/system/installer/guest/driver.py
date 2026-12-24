#!/usr/bin/env python3
"""Operates the installer like a person: finds controls by role and name through
the accessibility interface, then clicks and types with the X server's mouse and
keyboard. Prints TEST-PASS or TEST-FAIL. Runs in the test virtual machine only.
"""

import os
import re
import shutil
import subprocess
import sys
import time

import gi

gi.require_version("Atspi", "2.0")
from gi.repository import Atspi, GLib  # noqa: E402

RESULTS = os.environ["RESULTS"]
# Newer versions of the accessibility library renamed some roles.
ROLE_NAMES = {"button": "push button"}
USER = "tester"
PASSWORD = "Violet-Kayak-83-Lamp"
PASSPHRASE = "correct horse 42"
INSTALL_TIMEOUT = 60 * 60


class TestFailure(Exception):
    pass


def log(text):
    print(f"[driver] {time.strftime('%H:%M:%S')} {text}", flush=True)


shots = 0


def screenshot(name):
    global shots
    shots += 1
    # Xvfb keeps the screen in this file, in xwd format.
    shutil.copyfile(f"{RESULTS}/Xvfb_screen0", f"{RESULTS}/{shots:02d}-{name}.xwd")


def xdotool(*args):
    subprocess.run(["xdotool", *args], check=True)


def application():
    desktop = Atspi.get_desktop(0)
    for index in range(desktop.get_child_count()):
        app = desktop.get_child_at_index(index)
        if app and "calamares" in (app.get_name() or "").lower():
            return app
    return None


def walk(node):
    """Yields every accessible that is showing. Hidden pages and the entries of
    lists are left out: there are thousands of them, and each takes a round trip.
    The tree changes while it is read, so nodes that vanish are skipped."""
    try:
        node.clear_cache_single()
        role = node.get_role_name()
        if role != "application" and not has(node, Atspi.StateType.SHOWING):
            return
        yield node
        if role in ("combo box", "list", "tree", "table", "tree table", "scroll bar"):
            return
        children = [node.get_child_at_index(i) for i in range(node.get_child_count())]
    except (GLib.Error, AttributeError):
        return
    for child in children:
        if child is not None:
            yield from walk(child)


def has(node, state):
    return node.get_state_set().contains(state)


def find(role, pattern=None, enabled=True, all_matches=False):
    """Finds showing controls by role name and by regular expression on the
    name or description."""
    app = application()
    found = []
    for node in walk(app) if app else ():
        try:
            if ROLE_NAMES.get(node.get_role_name(), node.get_role_name()) != role:
                continue
            if enabled and not has(node, Atspi.StateType.ENABLED):
                continue
            text = f"{node.get_name() or ''}\n{node.get_description() or ''}".replace("&", "")
            if pattern and not re.search(pattern, text, re.I | re.M):
                continue
        except GLib.Error:
            continue
        found.append(node)
    if all_matches:
        return found
    return found[0] if found else None


def dump(name):
    with open(f"{RESULTS}/tree-{name}.txt", "w", encoding="utf-8") as out:
        app = application()
        for node in walk(app) if app else ():
            try:
                box = node.get_extents(Atspi.CoordType.SCREEN)
                enabled = "" if has(node, Atspi.StateType.ENABLED) else " disabled"
                checked = " checked" if has(node, Atspi.StateType.CHECKED) else ""
                out.write(
                    f"{node.get_role_name()} {node.get_name()!r} {node.get_description()!r} "
                    f"{box.x},{box.y} {box.width}x{box.height}{enabled}{checked}\n"
                )
            except GLib.Error:
                pass


def wait(role, pattern=None, timeout=180, enabled=True):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        node = find(role, pattern, enabled)
        if node:
            return node
        if not alive():
            raise TestFailure("the installer stopped running")
        time.sleep(1)
    raise TestFailure(f"no {role} {pattern!r} after {timeout} s")


def alive():
    with open(f"{RESULTS}/calamares.pid", encoding="ascii") as file:
        pid = int(file.read())
    try:
        with open(f"/proc/{pid}/stat", encoding="ascii") as file:
            return file.read().rsplit(")", 1)[1].split()[0] != "Z"
    except OSError:
        return False


def click(node, x_part=0.5, y_part=0.5):
    box = node.get_extents(Atspi.CoordType.SCREEN)
    if box.width <= 0 or box.height <= 0:
        raise TestFailure(f"{node.get_name()!r} has no place on the screen")
    x, y = int(box.x + box.width * x_part), int(box.y + box.height * y_part)
    xdotool("mousemove", str(x), str(y), "click", "1")
    time.sleep(1)


def click_choice(node):
    """Radio buttons and check boxes react on their left part only."""
    box = node.get_extents(Atspi.CoordType.SCREEN)
    click(node, min(0.5, 10 / max(box.width, 1)))


def type_into(node, text):
    click(node)
    xdotool("key", "ctrl+a")
    xdotool("type", "--delay", "60", text)
    time.sleep(1)


def next_page(page):
    screenshot(page)
    dump(page)
    click(wait("push button", r"^Next"))
    log(f"left page {page}")
    time.sleep(3)


def page_text():
    return "\n".join(node.get_name() or "" for node in find("label", all_matches=True))


def pass_simple_pages():
    """Goes from the first page to the partition page and keeps the defaults."""
    wait("push button", r"^Next", timeout=300)
    log("the installer is on the screen")
    for number in range(1, 8):
        if find("radio button", r"Erase disk|Manual partitioning", enabled=False):
            return
        next_page(f"page{number}")
    raise TestFailure("the partition page did not appear")


def check_no_default_choice():
    chosen = [
        node.get_name()
        for node in find("radio button", all_matches=True)
        if has(node, Atspi.StateType.CHECKED)
    ]
    if chosen:
        raise TestFailure(f"the partition page preselects {chosen}")
    if find("push button", r"^Next"):
        raise TestFailure("the partition page can be left without a choice")
    log("no disk action is preselected")


def choose_partitions(scenario):
    wait("radio button", r"Erase disk", timeout=300)
    screenshot("partition-start")
    dump("partition-start")
    check_no_default_choice()
    if scenario == "dual-boot":
        click_choice(wait("radio button", r"Install alongside"))
        dump("partition-alongside")
        screenshot("partition-alongside")
        pick_partition_to_shrink()
    else:
        click_choice(wait("radio button", r"Erase disk"))
    if scenario == "uefi-encrypted":
        click_choice(wait("check box", r"Encrypt system"))
        time.sleep(2)
        dump("partition-encrypt")
        fields = find("password text", all_matches=True) or find("text", all_matches=True)
        if len(fields) < 2:
            raise TestFailure("no passphrase fields")
        for field in fields[:2]:
            type_into(field, PASSPHRASE)
    next_page("partition-chosen")


def pick_partition_to_shrink():
    """The bar beside "Current:" shows the partitions. The existing system fills
    nearly all of it, so a click in its middle selects that system."""
    label = wait("label", r"^Current:").get_extents(Atspi.CoordType.SCREEN)
    for bar in find("filler", all_matches=True):
        box = bar.get_extents(Atspi.CoordType.SCREEN)
        if box.width > 300 and box.height < 60 and abs(box.y - label.y) < 10:
            click(bar)
            time.sleep(3)
            screenshot("partition-to-shrink")
            return
    raise TestFailure("the partition bar is not reachable")


def fill_users():
    wait("label", r"What is your name", timeout=180)
    dump("users-empty")
    fields = find("text", all_matches=True) + find("password text", all_matches=True)
    fields.sort(
        key=lambda node: (
            node.get_extents(Atspi.CoordType.SCREEN).y,
            node.get_extents(Atspi.CoordType.SCREEN).x,
        )
    )
    if len(fields) < 5:
        raise TestFailure(f"expected 5 fields on the user page, found {len(fields)}")
    for field, text in zip(fields, ("Test Person", USER, "nexus-vm", PASSWORD, PASSWORD)):
        type_into(field, text)
    next_page("users")


def confirm_dialog(button):
    node = wait("push button", button, timeout=60)
    screenshot("confirm")
    dump("confirm")
    click(node)


def run_install():
    click(wait("push button", r"^Install$"))
    confirm_dialog(r"^Install Now")
    log("installation started")
    end = time.monotonic() + INSTALL_TIMEOUT
    count = 0
    while time.monotonic() < end:
        if not alive():
            raise TestFailure("the installer stopped running")
        text = page_text()
        if re.search(r"All done", text):
            screenshot("finished")
            log("installation finished")
            return
        if re.search(r"Installation Failed|Setup Failed", text, re.I):
            screenshot("failed")
            dump("failed")
            raise TestFailure("the installer reports a failure: " + text[:1500])
        if count % 12 == 0:
            screenshot("progress")
            log("progress: " + " | ".join(text.split("\n"))[-160:])
        count += 1
        time.sleep(10)
    raise TestFailure("the installation did not finish in time")


def cancel():
    click(wait("push button", r"^Install$"))
    confirm_dialog(r"^Go Back")
    if not find("push button", r"^Install$"):
        raise TestFailure("going back did not return to the summary")
    click(wait("push button", r"^Cancel$"))
    time.sleep(3)
    yes = find("push button", r"Yes|^Cancel( setup| installation)")
    screenshot("cancel")
    if yes:
        click(yes)
    for _ in range(60):
        if not alive():
            log("the installer closed after Cancel")
            return
        time.sleep(1)
    raise TestFailure("the installer stays open after Cancel")


def main():
    scenario = sys.argv[1]
    try:
        pass_simple_pages()
        choose_partitions(scenario)
        fill_users()
        wait("push button", r"^Install$", timeout=120)
        screenshot("summary")
        dump("summary")
        if scenario == "cancel-before-confirm":
            cancel()
        else:
            run_install()
    except (TestFailure, GLib.Error, subprocess.CalledProcessError) as error:
        screenshot("error")
        dump("error")
        print(f"TEST-FAIL {error}", flush=True)
        return 1
    print("TEST-PASS", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
