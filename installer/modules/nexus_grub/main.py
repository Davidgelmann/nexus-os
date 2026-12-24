"""Keeps GRUB updates in the folder that Ubuntu's signed GRUB reads.

Package updates run grub-install without a folder name, and it then uses the
first word of GRUB_DISTRIBUTOR. The signed GRUB always reads /EFI/ubuntu, so
"NEXUS OS" would put updates in a folder of their own. Both programs read the
file below as shell code. Only grub-mkconfig sets grub_mkconfig_dir, so the menu
can still say NEXUS OS.
"""

import os

import libcalamares

PATH = "etc/default/grub.d/nexus.cfg"
CONTENT = """\
# Written by the NEXUS OS installer.
# grub-install needs "Ubuntu", because the signed GRUB reads /EFI/ubuntu.
# grub-mkconfig uses the other name for the menu.
GRUB_DISTRIBUTOR="Ubuntu"
if [ -n "${grub_mkconfig_dir:-}" ]; then
    GRUB_DISTRIBUTOR="NEXUS OS"
fi
"""


def pretty_name():
    return "Naming the boot menu."


def run():
    root = libcalamares.globalstorage.value("rootMountPoint")
    if not root:
        return ("Boot menu not set up", "The new system is not mounted.")
    path = os.path.join(root, PATH)
    try:
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8") as file:
            file.write(CONTENT)
        os.chmod(path, 0o644)
    except OSError as error:
        return ("Boot menu not set up", str(error))
    return None
