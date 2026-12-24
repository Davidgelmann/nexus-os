//! A computer that the tests pretend to have, with an NVIDIA graphics card.

use std::fs;
use std::os::unix::fs::{PermissionsExt, symlink};
use std::path::{Path, PathBuf};

use nexus_gaming::Sources;
use tempfile::TempDir;

/// The output of `vulkaninfo` for llvmpipe, recorded on Ubuntu 26.04.
const VULKANINFO: &str = include_str!("../data/vulkaninfo-lavapipe.txt");
const PCI: &str = "sys/devices/pci0000:00/0000:01:00.0";
pub const PATH: &str = "/io/github/davidgelmann/Nexus1/Gaming";

pub struct Computer {
    root: TempDir,
}

impl Computer {
    /// Freshly installed: NVIDIA's driver runs, nothing for games is there.
    pub fn new() -> Self {
        let computer = Self {
            root: tempfile::tempdir().unwrap(),
        };
        for (file, content) in [
            (&*format!("{PCI}/class"), "0x030000\n"),
            (&format!("{PCI}/vendor"), "0x10de\n"),
            (&format!("{PCI}/device"), "0x2684\n"),
            ("sys/module/nvidia/version", "580.95.05\n"),
            ("proc/sys/kernel/osrelease", "7.0.0-56-generic\n"),
            ("proc/sys/vm/max_map_count", "1048576\n"),
            (
                "modules/7.0.0-56-generic/modules.dep",
                "kernel/drivers/misc/ntsync.ko.zst:\n",
            ),
            ("modules-load.conf", "ntsync\n"),
            (
                "pci.ids",
                "10de  NVIDIA Corporation\n\t2684  AD102 [GeForce RTX 4090]\n",
            ),
            ("foreign", "i386\n"),
            (
                "packages",
                "libnvidia-gl-580 amd64 580.95.05-0ubuntu1 installed\n",
            ),
        ] {
            computer.write(file, content);
        }
        computer.link("sys/bus/pci/devices/0000:01:00.0", PCI);
        computer.bind("nvidia");
        computer.program("dpkg", "cat \"$ROOT/foreign\"");
        // It fails, but prints what it found, when it does not know a name.
        computer.program("dpkg-query", "cat \"$ROOT/packages\"; exit 1");
        computer.set_vulkan(
            &VULKANINFO
                .replace("0x10005", "0x10de")
                .replace("0x0000", "0x2684")
                .replace("TYPE_CPU", "TYPE_DISCRETE_GPU"),
        );
        computer
    }

    pub fn sources(&self) -> Sources {
        Sources {
            sys: self.path("sys"),
            proc: self.path("proc"),
            dev: self.path("dev"),
            modules: self.path("modules"),
            modules_load: self.path("modules-load.conf"),
            pci_ids: self.path("pci.ids"),
            flatpak: vec![self.path("flatpak-user"), self.path("flatpak-system")],
            vulkaninfo: self.path("vulkaninfo"),
            dpkg: self.path("dpkg"),
            dpkg_query: self.path("dpkg-query"),
        }
    }

    /// Changes the driver of the graphics card.
    pub fn bind(&self, driver: &str) {
        let link = format!("{PCI}/driver");
        let _ = fs::remove_file(self.path(&link));
        self.link(&link, &format!("sys/bus/pci/drivers/{driver}"));
    }

    pub fn set_vulkan(&self, summary: &str) {
        self.write("summary", summary);
        self.program("vulkaninfo", "cat \"$ROOT/summary\"");
    }

    /// Only the processor draws.
    pub fn set_software_rendering(&self) {
        self.set_vulkan(VULKANINFO);
    }

    /// As the real one does without any driver.
    pub fn remove_vulkan_drivers(&self) {
        self.program(
            "vulkaninfo",
            "echo 'ERROR at ./vulkaninfo.h:611:vkCreateInstance failed with \
             ERROR_INCOMPATIBLE_DRIVER'; exit 1",
        );
    }

    pub fn add_packages(&self, lines: &str) {
        let list = fs::read_to_string(self.path("packages")).unwrap();
        self.write("packages", &format!("{list}{lines}"));
    }

    pub fn remove(&self, file: &str) {
        fs::remove_file(self.path(file)).unwrap();
    }

    pub fn write(&self, file: &str, content: &str) {
        let path = self.path(file);
        fs::create_dir_all(path.parent().unwrap()).unwrap();
        // A new file replaces the old one, which can still be in use.
        let new = self.path("new-file");
        fs::write(&new, content).unwrap();
        fs::rename(new, path).unwrap();
    }

    fn program(&self, name: &str, script: &str) {
        let root = self.root.path().display();
        let new = self.path("new-program");
        fs::write(&new, format!("#!/bin/sh\nROOT='{root}'\n{script}\n")).unwrap();
        fs::set_permissions(&new, fs::Permissions::from_mode(0o755)).unwrap();
        fs::rename(new, self.path(name)).unwrap();
    }

    fn link(&self, from: &str, to: &str) {
        let (from, to) = (self.path(from), self.path(to));
        fs::create_dir_all(from.parent().unwrap()).unwrap();
        fs::create_dir_all(&to).unwrap();
        symlink(to, from).unwrap();
    }

    fn path(&self, path: &str) -> PathBuf {
        Path::new(self.root.path()).join(path)
    }
}
