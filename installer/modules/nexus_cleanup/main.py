"""Removes the installer and the live system's packages from the new system.

Calamares' own packages module runs "apt-get autoremove" after each removal. That
could take away packages the system needs, such as cryptsetup, which came with
the installer. This job removes only the packages in its configuration.
"""

import os
import subprocess

import libcalamares


def pretty_name():
    return "Removing the installer from the new system."


def installed_packages(status):
    """Reads the installed package names from the text of dpkg's status file."""
    names = set()
    for stanza in status.split("\n\n"):
        fields = dict(
            line.split(": ", 1)
            for line in stanza.splitlines()
            if line.startswith(("Package: ", "Status: "))
        )
        if fields.get("Status", "").endswith(" installed"):
            names.add(fields["Package"])
    return names


def commands(installed, keep, remove):
    """Returns the commands to run in the new system."""
    result = []
    kept = [name for name in keep if name in installed]
    removed = [name for name in remove if name in installed]
    if kept:
        result.append(["apt-mark", "manual"] + kept)
    if removed:
        result.append(
            ["env", "DEBIAN_FRONTEND=noninteractive", "apt-get", "--quiet", "--yes"]
            + ["--no-download", "purge"]
            + removed
        )
    return result


def run():
    root = libcalamares.globalstorage.value("rootMountPoint")
    if not root:
        return ("Installer not removed", "The new system is not mounted.")
    conf = libcalamares.job.configuration
    try:
        path = os.path.join(root, "var/lib/dpkg/status")
        with open(path, encoding="utf-8") as file:
            installed = installed_packages(file.read())
        for command in commands(installed, conf["keep"], conf["remove"]):
            libcalamares.utils.target_env_process_output(command)
    except OSError as error:
        return ("Installer not removed", str(error))
    except subprocess.CalledProcessError as error:
        # Left in place, casper's boot scripts could affect the new system.
        return (
            "Installer not removed",
            "{} failed with code {}.".format(error.cmd, error.returncode),
        )
    return None
