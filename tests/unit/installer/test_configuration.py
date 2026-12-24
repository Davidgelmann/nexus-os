"""Checks the installer's configuration files.

Run: python3 -m unittest discover -s tests/unit/installer
"""

import pathlib
import unittest

import jsonschema
import yaml

from calamares_stub import INSTALLER

SCHEMAS = pathlib.Path(__file__).parent / "schemas"
CONFIGURATION = INSTALLER / "configuration"
MODULES = INSTALLER / "modules"
# Calamares modules that read no configuration file.
WITHOUT_CONFIGURATION = {"summary", "localecfg", "networkcfg", "hwclock"}
# Calamares reads this key, but its schema has an old name for it.
MISSING_IN_SCHEMA = {"partition": {"directoryFilesystemRestrictions"}}


def load(path):
    return yaml.safe_load(path.read_text(encoding="utf-8"))


class Sequence(unittest.TestCase):
    def setUp(self):
        self.settings = load(INSTALLER / "calamares" / "settings.conf")
        self.phases = [next(iter(step.items())) for step in self.settings["sequence"]]
        self.shown = self.phases[0][1]
        self.executed = self.phases[1][1]

    def before(self, first, second):
        self.assertLess(self.executed.index(first), self.executed.index(second))

    def test_phases(self):
        self.assertEqual([kind for kind, _ in self.phases], ["show", "exec", "show"])

    def test_disk_is_written_only_after_summary_and_prompt(self):
        self.assertEqual(self.shown[-1], "summary")
        self.assertIn("partition", self.shown)
        self.assertIs(self.settings["prompt-install"], True)
        self.assertIs(self.settings["dont-chroot"], False)

    def test_every_module_has_its_files(self):
        used = set(self.shown) | set(self.executed) | set(self.phases[2][1])
        for name in used:
            with self.subTest(module=name):
                known = (SCHEMAS / (name + ".schema.yaml")).is_file()
                own = (MODULES / name / "main.py").is_file()
                known = known or name in WITHOUT_CONFIGURATION | {"initramfs"}
                self.assertTrue(known or own, "unknown module")
                if name not in WITHOUT_CONFIGURATION and not (
                    own and load(MODULES / name / "module.desc").get("noconfig")
                ):
                    self.assertTrue((CONFIGURATION / (name + ".conf")).is_file())
        # No leftover file that looks as if it had an effect.
        configured = {path.stem for path in CONFIGURATION.glob("*.conf")}
        self.assertEqual(configured - used, set())
        own = {path.parent.name for path in MODULES.glob("*/main.py")}
        self.assertEqual(own - used, set())

    def test_order_of_dependent_jobs(self):
        self.assertEqual(self.executed[0], "nexus_media")
        self.before("partition", "mount")
        self.before("mount", "unpackfs")
        self.before("nexus_kernel", "initramfs")
        self.before("keyboard", "nexus_keyboard")
        self.before("luksbootkeyfile", "fstab")
        self.before("fstab", "initramfs")
        self.before("luksbootkeyfile", "nexus_luks")
        self.before("nexus_luks", "initramfs")
        self.before("nexus_cleanup", "initramfs")
        self.before("grubcfg", "nexus_grub")
        self.before("nexus_grub", "bootloader")
        self.assertEqual(self.executed[-1], "umount")

    def test_own_modules_describe_themselves(self):
        for path in MODULES.glob("*/module.desc"):
            with self.subTest(module=path.parent.name):
                description = load(path)
                self.assertEqual(description["name"], path.parent.name)
                self.assertEqual(description["type"], "job")
                self.assertEqual(description["interface"], "python")


class Schemas(unittest.TestCase):
    def test_files_match_schemas(self):
        for path in sorted(CONFIGURATION.glob("*.conf")):
            schema = SCHEMAS / (path.stem + ".schema.yaml")
            if not schema.is_file():
                continue
            with self.subTest(module=path.stem):
                content = load(path)
                for key in MISSING_IN_SCHEMA.get(path.stem, ()):
                    content.pop(key)
                rules = load(schema)
                # The URL in "$schema" names no draft that the library knows.
                rules.pop("$schema")
                rules.pop("$id")
                jsonschema.Draft7Validator(rules).validate(content)


class Safety(unittest.TestCase):
    def conf(self, name):
        return load(CONFIGURATION / (name + ".conf"))

    def test_nothing_is_preselected_for_erasing(self):
        self.assertEqual(self.conf("partition")["initialPartitioningChoice"], "none")

    def test_signed_grub_can_open_the_disk(self):
        self.assertEqual(self.conf("partition")["luksGeneration"], "luks1")

    def test_secure_boot_fallback_is_kept(self):
        self.assertIs(self.conf("bootloader")["installEFIFallback"], False)
        self.assertEqual(self.conf("bootloader")["efiBootloaderId"], "ubuntu")

    def test_layout_supports_snapshots(self):
        partition = self.conf("partition")
        self.assertEqual(partition["defaultFileSystemType"], "btrfs")
        mounts = [entry.get("mountPoint") for entry in partition["partitionLayout"]]
        self.assertEqual(mounts, ["/"])
        subvolumes = {
            entry["mountPoint"]: entry["subvolume"]
            for entry in self.conf("mount")["btrfsSubvolumes"]
        }
        self.assertEqual(subvolumes, {"/": "/@", "/home": "/@home"})

    def test_accounts(self):
        users = self.conf("users")
        self.assertIs(users["setRootPassword"], False)
        self.assertIs(users["doAutologin"], False)
        self.assertIs(users["allowWeakPasswords"], False)
        self.assertGreaterEqual(users["passwordRequirements"]["minLength"], 8)

    def test_no_network_is_needed(self):
        requirements = self.conf("welcome")["requirements"]
        self.assertNotIn("internet", requirements["check"])
        self.assertNotIn("geoip", self.conf("welcome"))
        self.assertNotIn("geoip", self.conf("locale"))

    def test_initramfs_with_disk_key_is_private(self):
        self.assertIs(self.conf("initramfs")["be_unsafe"], False)

    def test_packages_are_not_both_kept_and_removed(self):
        cleanup = self.conf("nexus_cleanup")
        self.assertEqual(set(cleanup["keep"]) & set(cleanup["remove"]), set())


if __name__ == "__main__":
    unittest.main()
