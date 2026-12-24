"""Makes sure that the new system can open its encrypted disks.

- Checks that the installer's key file opens every encrypted partition.
  Calamares only logs a failure there, and the system would not start.
- Adds a second passphrase for GRUB, which always uses the US keyboard layout.
  It is what the same keys give there, so people press the same keys.
- Lets cryptsetup's initramfs hook copy the key file. Calamares has another way,
  an extra hook with "keyscript=/bin/cat". systemd does not support that option,
  so further encrypted partitions would stay closed.
"""

import ctypes
import os
import re
import subprocess

import libcalamares

CONFIG = "etc/cryptsetup-initramfs/conf-hook"
TIMEOUT = 300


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


def encrypted_partitions(partitions):
    """Returns (device, passphrase) of each partition that the installer opened."""
    return [
        (partition["device"], partition["luksPassphrase"])
        for partition in partitions or []
        if partition.get("mountPoint")
        and partition.get("luksMapperName")
        and partition.get("luksPassphrase")
    ]


class RuleNames(ctypes.Structure):
    _fields_ = [
        (name, ctypes.c_char_p)
        for name in ("rules", "model", "layout", "variant", "options")
    ]


def key_characters(layout, variant):
    """Returns {(key, shift): character} for a keyboard layout."""
    xkb = ctypes.CDLL("libxkbcommon.so.0")
    pointer = ctypes.c_void_p
    for name, result, arguments in (
        ("xkb_context_new", pointer, [ctypes.c_int]),
        (
            "xkb_keymap_new_from_names",
            pointer,
            [pointer, ctypes.POINTER(RuleNames), ctypes.c_int],
        ),
        ("xkb_keymap_min_keycode", ctypes.c_uint32, [pointer]),
        ("xkb_keymap_max_keycode", ctypes.c_uint32, [pointer]),
        (
            "xkb_keymap_key_get_syms_by_level",
            ctypes.c_int,
            [
                pointer,
                ctypes.c_uint32,
                ctypes.c_uint32,
                ctypes.c_uint32,
                ctypes.POINTER(ctypes.POINTER(ctypes.c_uint32)),
            ],
        ),
        ("xkb_keysym_to_utf32", ctypes.c_uint32, [ctypes.c_uint32]),
        ("xkb_keymap_unref", None, [pointer]),
        ("xkb_context_unref", None, [pointer]),
    ):
        function = getattr(xkb, name)
        function.restype, function.argtypes = result, arguments

    context = xkb.xkb_context_new(0)
    names = RuleNames(
        b"evdev", b"pc105", layout.encode(), (variant or "").encode(), b""
    )
    keymap = context and xkb.xkb_keymap_new_from_names(context, ctypes.byref(names), 0)
    if not keymap:
        raise ValueError("unknown keyboard layout {} {}".format(layout, variant))
    result = {}
    symbols = ctypes.POINTER(ctypes.c_uint32)()
    first, last = xkb.xkb_keymap_min_keycode(keymap), xkb.xkb_keymap_max_keycode(keymap)
    for key in range(first, last + 1):
        for shift in (0, 1):
            count = xkb.xkb_keymap_key_get_syms_by_level(
                keymap, key, 0, shift, ctypes.byref(symbols)
            )
            code = xkb.xkb_keysym_to_utf32(symbols[0]) if count == 1 else 0
            if code >= 32 and code != 127:
                result[key, shift] = chr(code)
    xkb.xkb_keymap_unref(keymap)
    xkb.xkb_context_unref(context)
    return result


def same_keys(passphrase, typed, received):
    """Translates what a person types into what a program with another layout
    receives. Returns None if a character needs more than a key and Shift."""
    keys = {}
    for key, character in typed.items():
        # The number pad gives digits on every layout, but only with Num Lock.
        if key in received:
            keys.setdefault(character, key)
    if any(character not in keys for character in passphrase):
        return None
    return "".join(received[keys[character]] for character in passphrase)


def grub_passphrase(passphrase, storage):
    """Returns the extra passphrase for GRUB, or None if none is needed."""
    layout = (storage.value("keyboardLayout") or "us").split(",")[0]
    variant = (storage.value("keyboardVariant") or "").split(",")[0]
    if (layout, variant) == ("us", ""):
        return None
    translated = same_keys(
        passphrase, key_characters(layout, variant), key_characters("us", "")
    )
    if translated is None:
        libcalamares.utils.warning(
            "The disk passphrase has characters that GRUB cannot read."
        )
    return translated if translated != passphrase else None


def cryptsetup(arguments, secret=None):
    """Runs cryptsetup without a shell. Secrets go through standard input, so
    they appear neither in the process list nor in the log."""
    subprocess.run(
        ["cryptsetup", "--batch-mode", *arguments],
        input=secret,
        stdin=subprocess.DEVNULL if secret is None else None,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.PIPE,
        check=True,
        timeout=TIMEOUT,
    )


def set_up_device(device, passphrase, key_path, storage):
    cryptsetup(["open", "--test-passphrase", "--key-file", key_path, device])
    try:
        extra = grub_passphrase(passphrase, storage)
    except (OSError, ValueError) as error:
        libcalamares.utils.warning("No passphrase for GRUB's layout: {}".format(error))
        return
    if extra:
        cryptsetup(
            ["luksAddKey", "--key-file", key_path, device], extra.encode() + b"\n"
        )
        libcalamares.utils.debug("Added the passphrase for GRUB's keyboard layout.")


def run():
    storage = libcalamares.globalstorage
    root = storage.value("rootMountPoint")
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
    for device, passphrase in encrypted_partitions(storage.value("partitions")):
        try:
            set_up_device(device, passphrase, key_path, storage)
        except subprocess.CalledProcessError as error:
            reason = error.stderr.decode(errors="replace").strip()
            return ("Disk encryption not set up", "{}: {}".format(device, reason))
        except (OSError, subprocess.TimeoutExpired) as error:
            return ("Disk encryption not set up", "{}: {}".format(device, error))
    with open(path, encoding="utf-8") as file:
        text = file.read()
    with open(path, "w", encoding="utf-8") as file:
        file.write(set_pattern(text, key_file))
    return None
