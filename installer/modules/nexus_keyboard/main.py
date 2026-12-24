"""Uses the chosen keyboard layout in Plasma and on the text console.

Calamares writes /etc/default/keyboard. Plasma on Wayland does not read that
file, so the layout also becomes Plasma's system-wide default. People can still
change it for themselves in the settings.
"""

import os
import shlex

import libcalamares


def pretty_name():
    return "Setting the keyboard layout."


def parse_keyboard(text):
    """Reads the XKB values from /etc/default/keyboard."""
    values = {}
    for line in text.splitlines():
        name, separator, value = line.strip().partition("=")
        if separator and name.startswith("XKB"):
            values[name] = "".join(shlex.split(value))
    return values


def render_kxkbrc(values):
    lines = [
        "[Layout]",
        "LayoutList=" + values["XKBLAYOUT"],
        "Use=true",
        "VariantList=" + values.get("XKBVARIANT", ""),
    ]
    if values.get("XKBMODEL"):
        lines.append("Model=" + values["XKBMODEL"])
    if values.get("XKBOPTIONS"):
        lines += ["Options=" + values["XKBOPTIONS"], "ResetOldOptions=true"]
    return "\n".join(lines) + "\n"


def run():
    root = libcalamares.globalstorage.value("rootMountPoint")
    if not root:
        return ("Keyboard layout not set", "The new system is not mounted.")
    try:
        path = os.path.join(root, "etc/default/keyboard")
        with open(path, encoding="utf-8") as file:
            values = parse_keyboard(file.read())
        if not values.get("XKBLAYOUT"):
            raise ValueError("no layout in " + path)
        xdg = os.path.join(root, "etc/xdg")
        os.makedirs(xdg, exist_ok=True)
        with open(os.path.join(xdg, "kxkbrc"), "w", encoding="utf-8") as file:
            file.write(render_kxkbrc(values))
    except (OSError, ValueError) as error:
        # The system works without it, with a US layout in Plasma.
        libcalamares.utils.warning("Plasma keyboard layout not set: {}".format(error))
        return None

    # Prepares the console keymap that is loaded at boot.
    if os.path.exists(os.path.join(root, "usr/bin/setupcon")):
        status = libcalamares.utils.target_env_call(["setupcon", "--save-only"])
        if status != 0:
            libcalamares.utils.warning("setupcon failed with code {}".format(status))
    return None
