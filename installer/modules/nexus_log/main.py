"""Saves the installation log in the new system, without passwords.

Runs near the end, so the log lacks the last steps. If the installation fails,
the log stays in the live session.
"""

import os
import re

import libcalamares

SESSION_LOG = "~/.cache/calamares/session.log"
# Calamares logs the command that sets the hashed password.
PASSWORD_HASH = re.compile(r"\$(?:y|gy|7|2[aby]|5|6|1)\$[./A-Za-z0-9$=,]+")


def pretty_name():
    return "Saving the installation log."


def collect_secrets(partitions, password):
    """Returns every secret that Calamares keeps in its global storage."""
    secrets = {partition.get("luksPassphrase") for partition in partitions or []}
    secrets.add(password)
    return {secret for secret in secrets if secret}


def redact(text, secrets):
    # Longest first, so that a secret inside another one leaves nothing behind.
    for secret in sorted(secrets, key=len, reverse=True):
        text = text.replace(secret, "[removed]")
    return PASSWORD_HASH.sub("[removed]", text)


def run():
    storage = libcalamares.globalstorage
    root = storage.value("rootMountPoint")
    if not root:
        return ("Log not saved", "The new system is not mounted.")

    # Calamares stores the password obscured. The same call reverses that.
    obscured = storage.value("password")
    secrets = collect_secrets(storage.value("partitions"), obscured)
    if obscured:
        secrets.add(libcalamares.utils.obscure(obscured))

    target = os.path.join(root, libcalamares.job.configuration["target"].lstrip("/"))
    try:
        source = os.path.expanduser(SESSION_LOG)
        with open(source, encoding="utf-8", errors="replace") as file:
            text = redact(file.read(), secrets)
        os.makedirs(os.path.dirname(target), exist_ok=True)
        # Readable by root only from the start.
        handle = os.open(target, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
        with os.fdopen(handle, "w", encoding="utf-8") as file:
            file.write(text)
    except OSError as error:
        # A missing log is no reason to fail a finished installation.
        libcalamares.utils.warning("Installation log not saved: {}".format(error))
    return None
