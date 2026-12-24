"""Reads the whole system image once before the disk is changed.

rsync skips files that it cannot read and Calamares accepts that, so a damaged
USB stick could give an incomplete system. This finds the damage while the disk
is still untouched.
"""

import hashlib
import os

import libcalamares

BLOCK = 4 * 1024 * 1024


def pretty_name():
    return "Checking the installation medium."


def expected_checksum(text, path):
    """Finds path in the output of md5sum. Returns None if it is not listed."""
    for line in text.splitlines():
        checksum, _, name = line.partition(" ")
        name = name.lstrip(" *")
        if os.path.normpath(name) == os.path.normpath(path):
            return checksum.lower()
    return None


def checksum(path, progress):
    """MD5 finds damage by accident. It does not prove where an image is from."""
    result = hashlib.md5(usedforsecurity=False)
    size = os.path.getsize(path)
    done = 0
    with open(path, "rb") as file:
        while block := file.read(BLOCK):
            result.update(block)
            done += len(block)
            progress(done / size)
    return result.hexdigest()


def run():
    conf = libcalamares.job.configuration
    medium, image = conf["medium"], conf["image"]
    advice = "Your disk was not changed. Write the installation medium again and retry."
    try:
        found = checksum(os.path.join(medium, image), libcalamares.job.setprogress)
    except OSError as error:
        return ("The installation medium is damaged", "{} {}".format(error, advice))

    expected = None
    try:
        with open(os.path.join(medium, conf["checksums"]), encoding="utf-8") as file:
            expected = expected_checksum(file.read(), image)
    except OSError as error:
        libcalamares.utils.warning("No checksum list: {}".format(error))
    if expected is None:
        libcalamares.utils.warning("The medium lists no checksum for " + image)
    elif expected != found:
        return (
            "The installation medium is damaged",
            "{} does not match its checksum. {}".format(image, advice),
        )
    return None
