"""Points APT in the new system at Ubuntu's normal archive.

The image is built from snapshot.ubuntu.com, which never gets updates. Sources
that already use the normal archive, and those of other vendors, stay as they
are.
"""

import os
import re

import libcalamares

# Sources that only make sense while building or running the live image.
BUILD_SOURCE = re.compile(r"\bsnapshot\.ubuntu\.com\b|\bcdrom:|\bfile:/*cdrom\b")
KEYRING = "/usr/share/keyrings/ubuntu-archive-keyring.gpg"


def pretty_name():
    return "Setting up software sources."


def split_entries(text, deb822):
    """Splits a sources file into the parts that can be kept or dropped."""
    if deb822:
        return [part for part in re.split(r"\n[ \t]*\n", text) if part.strip()]
    return text.splitlines()


def active_lines(entry):
    lines = [line.strip() for line in entry.splitlines()]
    return [line for line in lines if line and not line.startswith("#")]


def is_active(entry):
    lines = active_lines(entry)
    return bool(lines) and not any(
        re.fullmatch(r"enabled:\s*(no|false|0)", line, re.IGNORECASE) for line in lines
    )


def filter_sources(text, deb822):
    """Returns the text without build sources, and whether it changed."""
    entries = split_entries(text, deb822)
    kept = [
        entry
        for entry in entries
        if not (
            is_active(entry) and BUILD_SOURCE.search("\n".join(active_lines(entry)))
        )
    ]
    if len(kept) == len(entries):
        return text, False
    if not any(is_active(entry) for entry in kept):
        return "", True
    return ("\n\n" if deb822 else "\n").join(kept).rstrip("\n") + "\n", True


def uses_host(text, deb822, url):
    host = url.split("://", 1)[1].split("/", 1)[0]
    return any(
        is_active(entry)
        and re.search(
            r"//" + re.escape(host) + r"[/\s]", "\n".join(active_lines(entry)) + "\n"
        )
        for entry in split_entries(text, deb822)
    )


def codename(os_release):
    """Reads the Ubuntu release name, also if NEXUS OS sets its own names."""
    for key in ("UBUNTU_CODENAME", "VERSION_CODENAME"):
        match = re.search(
            r"^" + key + r"=[\"']?([a-z]+)[\"']?\s*$", os_release, re.MULTILINE
        )
        if match:
            return match.group(1)
    return None


def render_sources(name, archive, security, components):
    stanza = (
        "Types: deb\nURIs: {}\nSuites: {}\nComponents: {}\nSigned-By: " + KEYRING + "\n"
    )
    parts = " ".join(components)
    suites = "{0} {0}-updates {0}-backports".format(name)
    return "\n".join(
        [
            "# Ubuntu's software archive, written by the NEXUS OS installer.",
            stanza.format(archive, suites, parts),
            "# Security updates.",
            stanza.format(security, name + "-security", parts),
        ]
    )


def source_files(apt_dir):
    """Returns (path, is deb822) of every file that APT reads."""
    files = []
    main = os.path.join(apt_dir, "sources.list")
    if os.path.isfile(main):
        files.append((main, False))
    parts = os.path.join(apt_dir, "sources.list.d")
    if os.path.isdir(parts):
        for name in sorted(os.listdir(parts)):
            if name.endswith((".list", ".sources")):
                files.append((os.path.join(parts, name), name.endswith(".sources")))
    return files


def configure(root, archive, security, components):
    """Fixes the sources below root. Returns a list of the changes."""
    apt_dir = os.path.join(root, "etc/apt")
    changes = []
    found = set()
    for path, deb822 in source_files(apt_dir):
        with open(path, encoding="utf-8") as file:
            text = file.read()
        text, changed = filter_sources(text, deb822)
        if changed and text:
            with open(path, "w", encoding="utf-8") as file:
                file.write(text)
            changes.append("removed build sources from " + os.path.basename(path))
        elif changed:
            os.remove(path)
            changes.append("removed " + os.path.basename(path))
        for url in (archive, security):
            if uses_host(text, deb822, url):
                found.add(url)

    if found != {archive, security}:
        with open(os.path.join(root, "etc/os-release"), encoding="utf-8") as file:
            name = codename(file.read())
        if name is None:
            raise ValueError("/etc/os-release names no Ubuntu release")
        os.makedirs(os.path.join(apt_dir, "sources.list.d"), exist_ok=True)
        path = os.path.join(apt_dir, "sources.list.d", "ubuntu.sources")
        with open(path, "w", encoding="utf-8") as file:
            file.write(render_sources(name, archive, security, components))
        os.chmod(path, 0o644)
        changes.append("wrote ubuntu.sources for " + name)
    return changes


def run():
    root = libcalamares.globalstorage.value("rootMountPoint")
    if not root:
        return ("Software sources not set up", "The new system is not mounted.")
    conf = libcalamares.job.configuration
    try:
        changes = configure(root, conf["archive"], conf["security"], conf["components"])
    except (OSError, ValueError) as error:
        return ("Software sources not set up", str(error))
    libcalamares.utils.debug("APT sources: " + ("; ".join(changes) or "unchanged"))
    return None
