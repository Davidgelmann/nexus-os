"""Lets the initramfs open encrypted disks with the installer's key file.

cryptsetup's own initramfs hook copies key files that match KEYFILE_PATTERN.
Calamares has another way, an extra hook with "keyscript=/bin/cat". systemd does
not support that option, so further encrypted partitions would stay closed.
"""

import os
import re

import libcalamares

CONFIG = "etc/cryptsetup-initramfs/conf-hook"


def pretty_name():
    return "Setting up disk encryption."


def set_pattern(text, key_file):
    """Sets KEYFILE_PATTERN. Repeated calls give the same text."""
    line = 'KEYFILE_PATTERN="{}"'.format(key_file)
    lines = [
        entry
        for entry in text.splitlines()
        if not re.match(r"\s*KEYFILE_PATTERN=", entry)
    ]
    return "\n".join(lines + [line]) + "\n"


def run():
    root = libcalamares.globalstorage.value("rootMountPoint")
    if not root:
        return ("Disk encryption not set up", "The new system is not mounted.")
    key_file = libcalamares.job.configuration["keyFile"]
    key_path = os.path.join(root, key_file.lstrip("/"))
    if not os.path.exists(key_path):
        libcalamares.utils.debug("No key file, so nothing to set up.")
        return None

    path = os.path.join(root, CONFIG)
    if not os.path.isfile(path):
        return (
            "Disk encryption not set up",
            "The package cryptsetup-initramfs is missing from the image. The new "
            "system could not open its disk.",
        )
    os.chmod(key_path, 0o400)
    with open(path, encoding="utf-8") as file:
        text = file.read()
    with open(path, "w", encoding="utf-8") as file:
        file.write(set_pattern(text, key_file))
    return None
