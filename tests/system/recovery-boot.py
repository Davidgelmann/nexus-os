"""Runs the virtual machine of recovery-boot.sh and plays the person at it.

Usage: recovery-boot.py IMAGE EFI_VARIABLES GRUB_CONFIG LOG
"""

import os
import selectors
import subprocess
import sys
import time

# Without KVM a start takes some minutes. This is the limit for one step.
STEP_SECONDS = 900
# GRUB also takes Ctrl+N for the down key, which is one byte.
DOWN = b"\x0e"
FAILURES = (b"NEXUS-TEST FAIL",)


class Machine:
    def __init__(self, image, variables, log):
        accelerator = "kvm" if os.access("/dev/kvm", os.W_OK) else "tcg"
        self.command = [
            "qemu-system-x86_64",
            *("-machine", "q35", "-accel", accelerator),
            *("-cpu", "max", "-smp", "2", "-m", "1536"),
            *("-display", "none", "-monitor", "none", "-serial", "stdio"),
            *("-nic", "none"),
            *("-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd"),
            *("-drive", f"if=pflash,format=raw,file={variables}"),
            # The guest sees when data is really on the disk.
            *("-drive", f"if=virtio,format=raw,cache=writethrough,file={image}"),
        ]
        self.log = log
        self.process = None
        self.unread = b""

    def start(self, title):
        print(f"[vm] {title}", flush=True)
        self.log.write(f"\n===== {title}\n".encode())
        self.unread = b""
        self.process = subprocess.Popen(
            self.command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT
        )

    def wait_for(self, *texts, seconds=STEP_SECONDS):
        """Reads the console until one of the texts appears."""
        begin = time.monotonic()
        with selectors.DefaultSelector() as selector:
            selector.register(self.process.stdout, selectors.EVENT_READ)
            while True:
                found = [
                    (self.unread.index(text), text)
                    for text in (*texts, *FAILURES)
                    if text in self.unread
                ]
                if found:
                    position, text = min(found)
                    # A failure message counts once its whole line is there.
                    end = self.unread.find(b"\n", position)
                    if text in FAILURES and end >= 0:
                        raise SystemExit(self.unread[position:end].decode(errors="replace"))
                    if text not in FAILURES:
                        self.unread = self.unread[position + len(text) :]
                        elapsed = time.monotonic() - begin
                        print(f"[vm]   {text.decode()} after {elapsed:.0f} s", flush=True)
                        return
                left = begin + seconds - time.monotonic()
                if left <= 0 or not selector.select(left):
                    raise SystemExit(f"No {texts} within {seconds} seconds. See the console log.")
                data = os.read(self.process.stdout.fileno(), 65536)
                if not data:
                    raise SystemExit(f"The virtual machine ended before {texts}.")
                self.log.write(data)
                self.log.flush()
                self.unread += data

    def type(self, keys):
        self.process.stdin.write(keys)
        self.process.stdin.flush()

    def cut_power(self):
        if self.process and self.process.poll() is None:
            self.process.kill()
            self.process.wait()


def main():
    image, variables, grub_config, log_path = sys.argv[1:]
    with open(log_path, "wb") as log:
        machine = Machine(image, variables, log)
        try:
            machine.start("Start 1: install the bad update")
            machine.wait_for(b"NEXUS-TEST stage 1")
            machine.wait_for(b"NEXUS-TEST RESTART")

            print("[vm] Start 2: the broken system", flush=True)
            machine.wait_for(b"Kernel panic")
            machine.cut_power()

            machine.start("Start 3: the snapshot from the GRUB menu")
            machine.wait_for(b"System snapshots")
            # GRUB draws the menu before it reads keys.
            for key in [DOWN] * entries_above(grub_config) + [b"\r"]:
                time.sleep(1)
                machine.type(key)
            machine.wait_for(b"before an update")
            time.sleep(1)
            machine.type(b"\r")
            machine.wait_for(b"NEXUS-TEST stage menu")
            machine.wait_for(b"NEXUS-TEST CUT-POWER")
            machine.cut_power()

            machine.start("Start 4: the restored system, with a cancelled restore")
            machine.wait_for(b"NEXUS-TEST stage 3")
            machine.wait_for(b"NEXUS-TEST RESTART")
            print("[vm] Start 5: after the cancelled restore", flush=True)
            machine.wait_for(b"NEXUS-TEST stage 4")
            machine.wait_for(b"NEXUS-TEST RESTART")
            print("[vm] Start 6: after a restore with a normal restart", flush=True)
            machine.wait_for(b"NEXUS-TEST stage 5")
            machine.wait_for(b"NEXUS-TEST DONE")
        finally:
            machine.cut_power()


def entries_above(grub_config):
    """How many entries of the main menu are above the snapshots."""
    with open(grub_config, encoding="utf-8") as lines:
        above = 0
        for line in lines:
            if "submenu 'System snapshots'" in line:
                return above
            above += line.startswith(("menuentry ", "submenu "))
    raise SystemExit("The GRUB menu has no snapshots.")


main()
