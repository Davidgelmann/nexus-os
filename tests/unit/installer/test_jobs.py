"""Checks the installer's own job modules on temporary folders."""

import hashlib
import os
import pathlib
import shutil
import subprocess
import tempfile
import unittest

import yaml

from calamares_stub import INSTALLER, Storage, load_job

ARCHIVE = "http://archive.ubuntu.com/ubuntu/"
SECURITY = "http://security.ubuntu.com/ubuntu/"


class JobTest(unittest.TestCase):
    name = ""

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = pathlib.Path(folder.name)

    def write(self, path, text=""):
        target = self.root / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text, encoding="utf-8")
        return target

    def read(self, path):
        return (self.root / path).read_text(encoding="utf-8")

    def job(self, storage=None, **configuration):
        path = INSTALLER / "configuration" / (self.name + ".conf")
        settings = yaml.safe_load(path.read_text()) if path.is_file() else {}
        settings = {**(settings or {}), **configuration}
        return load_job(
            self.name, {"rootMountPoint": str(self.root), **(storage or {})}, settings
        )

    def mode(self, path):
        return (self.root / path).stat().st_mode & 0o777


class Kernel(JobTest):
    name = "nexus_kernel"

    def test_copies_the_running_kernel(self):
        running = os.uname().release
        (self.root / "usr/lib/modules" / running / "kernel").mkdir(parents=True)
        (self.root / "boot").mkdir()
        image = self.write("live/vmlinuz", "kernel")
        self.assertIsNone(self.job(liveKernel=str(image)).run())
        self.assertEqual(self.read("boot/vmlinuz-" + running), "kernel")
        self.assertEqual(self.mode("boot/vmlinuz-" + running), 0o600)

    def test_fails_for_another_missing_kernel(self):
        (self.root / "usr/lib/modules/1.0-other/kernel").mkdir(parents=True)
        image = self.write("live/vmlinuz", "kernel")
        result = self.job(liveKernel=str(image)).run()
        self.assertIn("1.0-other", result[1])

    def test_fails_without_any_kernel(self):
        # Header packages leave a folder like this.
        (self.root / "usr/lib/modules/1.0/build").mkdir(parents=True)
        self.assertEqual(self.job().run()[0], "No kernel found")

    def test_keeps_an_existing_kernel(self):
        (self.root / "usr/lib/modules/1.0/kernel").mkdir(parents=True)
        self.write("boot/vmlinuz-1.0", "original")
        self.assertIsNone(self.job().run())
        self.assertEqual(self.read("boot/vmlinuz-1.0"), "original")

    def test_kernels_have_no_holes(self):
        (self.root / "usr/lib/modules/1.0/kernel").mkdir(parents=True)
        kernel = self.write("boot/vmlinuz-1.0")
        with open(kernel, "wb") as file:
            file.write(b"start")
            file.truncate(4 * 1024 * 1024)
        kernel.chmod(0o600)
        before = kernel.read_bytes()
        self.assertLess(kernel.stat().st_blocks * 512, len(before))
        self.assertIsNone(self.job().run())
        self.assertGreaterEqual(kernel.stat().st_blocks * 512, len(before))
        self.assertEqual(kernel.read_bytes(), before)
        self.assertEqual(self.mode("boot/vmlinuz-1.0"), 0o600)


class Media(JobTest):
    name = "nexus_media"

    def check(self, checksum):
        self.write("casper/filesystem.squashfs", "image")
        if checksum:
            self.write("md5sum.txt", checksum + "  ./casper/filesystem.squashfs\n")
        return self.job(medium=str(self.root)).run()

    def test_accepts_a_good_medium(self):
        self.assertIsNone(self.check(hashlib.md5(b"image").hexdigest()))

    def test_refuses_a_damaged_medium(self):
        self.assertIn("not changed", self.check("0" * 32)[1])

    def test_refuses_an_unreadable_medium(self):
        self.assertIn("not changed", self.job(medium=str(self.root)).run()[1])

    def test_accepts_a_medium_without_checksums(self):
        self.assertIsNone(self.check(None))


class Grub(JobTest):
    name = "nexus_grub"

    def names(self, setup):
        script = setup + '. "$1"; echo "$GRUB_DISTRIBUTOR"'
        path = self.root / "etc/default/grub.d/nexus.cfg"
        return subprocess.run(
            ["sh", "-c", script, "sh", str(path)],
            check=True,
            capture_output=True,
            text=True,
        ).stdout.strip()

    def test_menu_and_folder_names_differ(self):
        self.assertIsNone(self.job().run())
        self.assertEqual(self.names(""), "Ubuntu")
        self.assertEqual(self.names("grub_mkconfig_dir=/etc/grub.d; "), "NEXUS OS")


class Apt(JobTest):
    name = "nexus_apt"
    parts = "etc/apt/sources.list.d/"

    def setUp(self):
        super().setUp()
        self.write("etc/os-release", 'ID=nexus\nUBUNTU_CODENAME="resolute"\n')

    def test_replaces_snapshot_sources(self):
        snapshot = "https://snapshot.ubuntu.com/ubuntu/20261223T000000Z"
        self.write(
            "etc/apt/sources.list",
            "deb [signed-by=/k.gpg] {0} resolute main\n"
            "deb {0} resolute-security main\n".format(snapshot),
        )
        self.assertIsNone(self.job().run())
        self.assertFalse((self.root / "etc/apt/sources.list").exists())
        text = self.read(self.parts + "ubuntu.sources")
        self.assertNotIn("snapshot", text)
        self.assertIn("URIs: " + ARCHIVE, text)
        self.assertIn("URIs: " + SECURITY, text)
        self.assertIn("Suites: resolute resolute-updates resolute-backports", text)
        self.assertIn("Suites: resolute-security", text)
        self.assertEqual(text.count("Signed-By:"), 2)

    def test_second_run_changes_nothing(self):
        job = self.job()
        job.run()
        first = self.read(self.parts + "ubuntu.sources")
        conf = job.libcalamares.job.configuration
        changes = job.configure(
            str(self.root), conf["archive"], conf["security"], conf["components"]
        )
        self.assertEqual(changes, [])
        self.assertEqual(self.read(self.parts + "ubuntu.sources"), first)

    def test_keeps_other_vendors_and_removes_the_cd(self):
        vendor = "Types: deb\nURIs: https://example.org/apt\nSuites: x\n"
        self.write(self.parts + "vendor.sources", vendor)
        self.write(
            self.parts + "cdrom.sources",
            "Types: deb\nURIs: file:/cdrom\nSuites: resolute\nComponents: main\n",
        )
        self.assertIsNone(self.job().run())
        self.assertEqual(self.read(self.parts + "vendor.sources"), vendor)
        self.assertFalse((self.root / self.parts / "cdrom.sources").exists())

    def test_comments_are_no_sources(self):
        text = (
            "# Not from snapshot.ubuntu.com\nTypes: deb\nURIs: https://example.com/\n"
        )
        self.assertEqual(self.job().filter_sources(text, True), (text, False))

    def test_disabled_archive_does_not_count(self):
        job = self.job()
        text = "Enabled: no\nTypes: deb\nURIs: {}\n".format(ARCHIVE)
        self.assertFalse(job.uses_host(text, True, ARCHIVE))

    def test_unknown_release_is_an_error(self):
        self.write("etc/os-release", "ID=nexus\n")
        self.assertIn("no Ubuntu release", self.job().run()[1])


class Keyboard(JobTest):
    name = "nexus_keyboard"

    def test_sets_the_plasma_default(self):
        self.write(
            "etc/default/keyboard",
            '# comment\nXKBMODEL="pc105"\nXKBLAYOUT="us,ru"\nXKBVARIANT=","\n'
            'XKBOPTIONS="grp:alt_shift_toggle"\nBACKSPACE="guess"\n',
        )
        self.write("usr/bin/setupcon")
        job = self.job()
        self.assertIsNone(job.run())
        self.assertEqual(
            self.read("etc/xdg/kxkbrc"),
            "[Layout]\nLayoutList=us,ru\nUse=true\nVariantList=,\nModel=pc105\n"
            "Options=grp:alt_shift_toggle\nResetOldOptions=true\n",
        )
        self.assertEqual(job.calls, [["setupcon", "--save-only"]])

    def test_missing_layout_does_not_stop_the_installation(self):
        self.assertIsNone(self.job().run())
        self.assertFalse((self.root / "etc/xdg/kxkbrc").exists())


class Luks(JobTest):
    name = "nexus_luks"
    hook = "etc/cryptsetup-initramfs/conf-hook"

    def test_does_nothing_without_encryption(self):
        self.write(self.hook, "#KEYFILE_PATTERN=\n")
        self.assertIsNone(self.job().run())
        self.assertEqual(self.read(self.hook), "#KEYFILE_PATTERN=\n")

    def test_sets_the_pattern_once(self):
        self.write("crypto_keyfile.bin", "key")
        self.write(self.hook, "#KEYFILE_PATTERN=\nKEYFILE_PATTERN=old\n")
        self.assertIsNone(self.job().run())
        self.assertIsNone(self.job().run())
        expected = '#KEYFILE_PATTERN=\nKEYFILE_PATTERN="/crypto_keyfile.bin"\n'
        self.assertEqual(self.read(self.hook), expected)
        self.assertEqual(self.mode("crypto_keyfile.bin"), 0o400)

    def test_fails_if_the_disk_could_not_be_opened(self):
        self.write("crypto_keyfile.bin", "key")
        self.assertIn("cryptsetup-initramfs", self.job().run()[1])

    def test_translates_to_the_same_keys(self):
        typed = {(1, 0): "z", (1, 1): "Z", (2, 0): "y", (3, 0): "a"}
        received = {(1, 0): "y", (1, 1): "Y", (2, 0): "z", (3, 0): "a"}
        same_keys = self.job().same_keys
        self.assertEqual(same_keys("Zay", typed, received), "Yaz")
        self.assertIsNone(same_keys("a@", typed, received))

    def test_german_layout(self):
        job = self.job()
        storage = Storage({"keyboardLayout": "de", "keyboardVariant": ""})
        extra = job.grub_passphrase("Crazy-Horse 42!", storage)
        self.assertEqual(extra, "Crayz/Horse 42!")

    def test_us_layout_needs_no_second_passphrase(self):
        job = self.job()
        self.assertIsNone(job.grub_passphrase("crazy", job.libcalamares.globalstorage))

    def test_only_partitions_of_the_new_system_count(self):
        ours = {
            "device": "/dev/a",
            "mountPoint": "/",
            "luksMapperName": "a",
            "luksPassphrase": "p",
        }
        foreign = {**ours, "device": "/dev/b", "mountPoint": ""}
        self.assertEqual(
            self.job().encrypted_partitions([ours, foreign, {"device": "/dev/c"}]),
            [("/dev/a", "p")],
        )

    @unittest.skipUnless(shutil.which("cryptsetup"), "needs cryptsetup")
    def test_real_key_slots(self):
        key = self.write("crypto_keyfile.bin", "key" * 100)
        disk = self.root / "disk"
        with open(disk, "wb") as file:
            file.truncate(32 * 1024 * 1024)
        job = self.job()
        fast = ["--type", "luks1", "--pbkdf-force-iterations", "1000"]
        try:
            job.cryptsetup(["luksFormat", *fast, str(disk), "-"], b"crazy")
        except subprocess.CalledProcessError as error:
            self.skipTest(error.stderr.decode())
        storage = Storage({"keyboardLayout": "de"})
        with self.assertRaises(subprocess.CalledProcessError):
            job.set_up_device(str(disk), "crazy", str(key), storage)
        job.cryptsetup(["luksAddKey", "--key-file", "-", str(disk), str(key)], b"crazy")
        job.set_up_device(str(disk), "crazy", str(key), storage)
        # "crazy" on a German keyboard is "crayz" on a US one.
        for passphrase in (b"crazy", b"crayz"):
            job.cryptsetup(["open", "--test-passphrase", str(disk)], passphrase)


class Cleanup(JobTest):
    name = "nexus_cleanup"
    status = (
        "Package: calamares\nStatus: install ok installed\nVersion: 3\n\n"
        "Package: casper\nStatus: deinstall ok config-files\n\n"
        "Package: cryptsetup\nStatus: install ok installed\n"
    )

    def test_acts_only_on_installed_packages(self):
        self.write("var/lib/dpkg/status", self.status)
        job = self.job()
        self.assertIsNone(job.run())
        self.assertEqual(job.calls[0], ["apt-mark", "manual", "cryptsetup"])
        self.assertEqual(job.calls[1][-2:], ["purge", "calamares"])
        self.assertIn("--no-download", job.calls[1])
        self.assertEqual(len(job.calls), 2)

    def test_does_nothing_if_nothing_is_installed(self):
        self.write("var/lib/dpkg/status")
        job = self.job()
        self.assertIsNone(job.run())
        self.assertEqual(job.calls, [])


class Log(JobTest):
    name = "nexus_log"

    def test_removes_password_hashes(self):
        text = "usermod -p $y$j9T$abc./X$defGHI012 tester"
        self.assertEqual(self.job().redact(text, set()), "usermod -p [removed] tester")

    def test_saves_the_log_without_secrets(self):
        job = self.job()
        obscured = job.libcalamares.utils.obscure("user secret")
        job = self.job(
            {
                "password": obscured,
                "partitions": [{"luksPassphrase": "disk secret"}, {"device": "x"}],
            }
        )
        log = self.write("session.log", "a user secret b disk secret c " + obscured)
        job.SESSION_LOG = str(log)
        self.assertIsNone(job.run())
        self.assertEqual(
            self.read("var/log/installer/calamares.log"),
            "a [removed] b [removed] c [removed]",
        )
        self.assertEqual(self.mode("var/log/installer/calamares.log"), 0o600)

    def test_removes_overlapping_secrets(self):
        self.assertEqual(
            self.job().redact("x secret2 y", {"secret", "secret2"}), "x [removed] y"
        )

    def test_missing_log_does_not_stop_the_installation(self):
        job = self.job()
        job.SESSION_LOG = str(self.root / "none")
        self.assertIsNone(job.run())


if __name__ == "__main__":
    unittest.main()
