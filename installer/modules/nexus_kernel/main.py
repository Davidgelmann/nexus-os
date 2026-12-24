"""Makes sure that every kernel in the new system has its image in /boot.

A live image may store the kernel only next to the squashfs file. Without a
kernel in /boot there would be no initramfs and no GRUB menu entry.

Calamares copies files with "rsync --sparse". GRUB cannot read files with holes
from Btrfs, so the kernels are also written again without them.
"""

import os
import shutil

import libcalamares


def pretty_name():
    return "Checking the kernel."


def missing_kernels(root):
    """Returns (kernel versions with modules, those without a /boot image)."""
    modules = os.path.join(root, "usr/lib/modules")
    versions = []
    if os.path.isdir(modules):
        # Header packages create folders here too, but those have no modules.
        versions = sorted(
            name
            for name in os.listdir(modules)
            if os.path.isdir(os.path.join(modules, name, "kernel"))
        )
    missing = [
        version
        for version in versions
        if not os.path.isfile(os.path.join(root, "boot", "vmlinuz-" + version))
    ]
    return versions, missing


def install_kernel(root, version, image):
    target = os.path.join(root, "boot", "vmlinuz-" + version)
    shutil.copyfile(image, target)
    # The mode that Ubuntu's kernel packages use.
    os.chmod(target, 0o600)


def fill_holes(path):
    """Replaces a file by a copy in which zeros take up space."""
    copy = path + ".nexus-new"
    # Reading and writing in blocks never creates holes. copyfile may.
    with open(path, "rb") as source, open(copy, "wb") as target:
        shutil.copyfileobj(source, target, 1024 * 1024)
        target.flush()
        os.fsync(target.fileno())
    shutil.copystat(path, copy)
    os.replace(copy, path)


def run():
    root = libcalamares.globalstorage.value("rootMountPoint")
    if not root:
        return ("Kernel not checked", "The new system is not mounted.")

    versions, missing = missing_kernels(root)
    if not versions:
        return ("No kernel found", "The installation image has no kernel modules.")

    running = os.uname().release
    image = libcalamares.job.configuration["liveKernel"]
    if running in missing and os.path.isfile(image):
        install_kernel(root, running, image)
        missing.remove(running)
        libcalamares.utils.debug("Copied kernel {} from {}".format(running, image))

    if missing:
        return (
            "Kernel missing",
            "The installation image has no kernel file for: " + ", ".join(missing),
        )
    for version in versions:
        fill_holes(os.path.join(root, "boot", "vmlinuz-" + version))
    return None
