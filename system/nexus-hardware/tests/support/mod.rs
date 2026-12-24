//! The computer and the system services that the tests pretend to have.

use std::fs;
use std::os::unix::fs::{PermissionsExt, symlink};
use std::path::{Path, PathBuf};

use nexus_hardware::Sources;
use tempfile::TempDir;
use zbus::Connection;

/// In the tree, so that a test can check that it stays there.
pub const SERIAL: &str = "SECRET-SERIAL-4711";

const DEVICES: &str = concat!(
    env!("CARGO_MANIFEST_DIR"),
    "/tests/data/ubuntu-drivers-devices.txt"
);

/// A sysfs and procfs tree of a laptop, with one device of an ARM board.
pub struct Tree {
    root: TempDir,
}

impl Tree {
    pub fn new() -> Self {
        let tree = Self {
            root: tempfile::tempdir().unwrap(),
        };
        tree.write_summary();
        let pci = "devices/pci0000:00";
        // A bridge, which is not in the list.
        tree.pci(
            &format!("{pci}/0000:00:01.0"),
            0x060400,
            0x8086,
            0xa70d,
            "pcieport",
        );
        tree.pci(
            &format!("{pci}/0000:00:14.0"),
            0x0c0330,
            0x8086,
            0x7a60,
            "xhci_hcd",
        );
        // "Multimedia audio" is 0401, this card says 0480: only sound tells.
        let audio = format!("{pci}/0000:00:1f.3");
        tree.pci(&audio, 0x048000, 0x8086, 0x7a50, "snd_hda_intel");
        tree.class("sound", "card0", &audio);
        tree.pci(
            &format!("{pci}/0000:00:01.0/0000:01:00.0"),
            0x030000,
            0x10de,
            0x2684,
            "",
        );

        let hub = format!("{pci}/0000:00:14.0/usb1");
        tree.usb(&hub, "09", ("1d6b", "0002"), None, &[("09", "hub")]);
        tree.usb(
            &format!("{hub}/1-1"),
            "00",
            ("0781", "5581"),
            Some(("SanDisk", "Ultra")),
            &[("08", "usb-storage")],
        );
        let network = format!("{hub}/1-2");
        tree.usb(&network, "00", ("0bda", "8153"), None, &[("ff", "r8152")]);
        tree.class("net", "enx00", &format!("{network}/1-2:1.0"));
        let camera = format!("{hub}/1-3");
        tree.usb(
            &camera,
            "ef",
            ("046d", "0825"),
            Some(("Logitech", "HD Webcam")),
            &[("0e", "uvcvideo"), ("01", "snd-usb-audio")],
        );
        tree.class("sound", "card1", &format!("{camera}/1-3:1.1"));

        let ethernet = "devices/platform/scb/fd580000.ethernet";
        fs::create_dir_all(tree.sys(ethernet)).unwrap();
        tree.link(
            &format!("{ethernet}/driver"),
            "bus/platform/drivers/bcmgenet",
        );
        tree.link(&format!("{ethernet}/subsystem"), "bus/platform");
        tree.class("net", "eth0", ethernet);
        // Has no hardware behind it.
        fs::create_dir_all(tree.sys("class/net/lo")).unwrap();

        tree.write(
            "pci.ids",
            "8086  Intel Corporation\n10de  NVIDIA Corporation\n\t2684  AD102 [GeForce RTX 4090]\n",
        );
        tree.write_tool(&format!(
            "case \"$1\" in\n\
             devices) cat '{DEVICES}'\n\
             printf '== plugin ==\\ndriver   : dbus-daemon - distro free\\n\\n' ;;\n\
             list) echo 'nvidia-driver-580, (kernel modules provided by \
             linux-modules-nvidia-580-generic)' ;;\n\
             *) exit 2 ;;\n\
             esac"
        ));
        tree.write_program("detect-virt", "echo none; exit 1");
        tree
    }

    pub fn sources(&self) -> Sources {
        Sources {
            sys: self.path("sys"),
            proc: self.path("proc"),
            pci_ids: self.path("pci.ids"),
            ubuntu_drivers: self.path("ubuntu-drivers"),
            detect_virt: self.path("detect-virt"),
        }
    }

    pub fn write_tool(&self, script: &str) {
        self.write_program("ubuntu-drivers", script);
    }

    pub fn remove_tool(&self) {
        fs::remove_file(self.path("ubuntu-drivers")).unwrap();
    }

    /// Gives a PCI device a driver.
    pub fn bind(&self, device: &str, driver: &str) {
        let device = format!("bus/pci/devices/{device}/driver");
        self.link(&device, &format!("bus/pci/drivers/{driver}"));
    }

    pub fn enable_secure_boot(&self) {
        let directory = self.sys("firmware/efi/efivars");
        fs::create_dir_all(&directory).unwrap();
        let name = "SecureBoot-8be4df61-93ca-11d2-aa0d-00e098032b8c";
        fs::write(directory.join(name), [6, 0, 0, 0, 1]).unwrap();
    }

    fn write_summary(&self) {
        for (file, content) in [
            ("sys/class/dmi/id/sys_vendor", "Framework\n"),
            ("sys/class/dmi/id/product_name", "To Be Filled By O.E.M.\n"),
            ("sys/class/dmi/id/product_serial", SERIAL),
            ("sys/class/dmi/id/chassis_type", "10\n"),
            ("sys/class/dmi/id/bios_version", "03.05\n"),
            ("proc/sys/kernel/hostname", "fixture\n"),
            ("proc/sys/kernel/osrelease", "7.0.0-56-generic\n"),
            ("proc/sys/kernel/arch", "x86_64\n"),
            ("proc/meminfo", "MemTotal:       16000000 kB\n"),
            (
                "proc/cpuinfo",
                "processor\t: 0\nmodel name\t: AMD Ryzen 7 7840U\n\n\
                 processor\t: 1\nmodel name\t: AMD Ryzen 7 7840U\n",
            ),
        ] {
            self.write(file, content);
        }
    }

    fn pci(&self, path: &str, class: u32, vendor: u16, device: u16, driver: &str) {
        self.write(&format!("sys/{path}/class"), &format!("{class:#08x}\n"));
        self.write(&format!("sys/{path}/vendor"), &format!("{vendor:#06x}\n"));
        self.write(&format!("sys/{path}/device"), &format!("{device:#06x}\n"));
        let name = path.rsplit('/').next().unwrap();
        self.link(&format!("bus/pci/devices/{name}"), path);
        if !driver.is_empty() {
            self.link(
                &format!("{path}/driver"),
                &format!("bus/pci/drivers/{driver}"),
            );
        }
    }

    fn usb(
        &self,
        path: &str,
        class: &str,
        (vendor, product): (&str, &str),
        names: Option<(&str, &str)>,
        interfaces: &[(&str, &str)],
    ) {
        self.write(&format!("sys/{path}/bDeviceClass"), class);
        self.write(&format!("sys/{path}/idVendor"), vendor);
        self.write(&format!("sys/{path}/idProduct"), product);
        self.write(&format!("sys/{path}/serial"), SERIAL);
        if let Some((manufacturer, product)) = names {
            self.write(&format!("sys/{path}/manufacturer"), manufacturer);
            self.write(&format!("sys/{path}/product"), product);
        }
        let name = path.rsplit('/').next().unwrap();
        self.link(&format!("bus/usb/devices/{name}"), path);
        for (number, (class, driver)) in interfaces.iter().enumerate() {
            let interface = format!("{path}/{name}:1.{number}");
            self.write(&format!("sys/{interface}/bInterfaceClass"), class);
            self.link(
                &format!("{interface}/driver"),
                &format!("bus/usb/drivers/{driver}"),
            );
            self.link(&format!("bus/usb/devices/{name}:1.{number}"), &interface);
        }
    }

    fn class(&self, class: &str, name: &str, device: &str) {
        self.link(&format!("class/{class}/{name}/device"), device);
    }

    /// A link inside of sysfs. Its target has to exist.
    fn link(&self, from: &str, to: &str) {
        let (from, to) = (self.sys(from), self.sys(to));
        fs::create_dir_all(from.parent().unwrap()).unwrap();
        fs::create_dir_all(&to).unwrap();
        symlink(to, from).unwrap();
    }

    fn write_program(&self, name: &str, script: &str) {
        // A new file replaces the old one, which can still be running.
        let path = self.path(name);
        let new = self.path("new-program");
        fs::write(&new, format!("#!/bin/sh\n{script}\n")).unwrap();
        fs::set_permissions(&new, fs::Permissions::from_mode(0o755)).unwrap();
        fs::rename(new, path).unwrap();
    }

    fn write(&self, file: &str, content: &str) {
        let path = self.path(file);
        fs::create_dir_all(path.parent().unwrap()).unwrap();
        fs::write(path, content).unwrap();
    }

    fn sys(&self, path: &str) -> PathBuf {
        self.path("sys").join(path)
    }

    fn path(&self, path: &str) -> PathBuf {
        Path::new(self.root.path()).join(path)
    }
}

/// systemd-hostnamed, as far as the service uses it.
pub struct FakeHostname {
    connection: Connection,
}

struct Hostname {
    name: String,
}

#[zbus::interface(name = "org.freedesktop.hostname1")]
impl Hostname {
    #[zbus(property)]
    fn hostname(&self) -> &str {
        &self.name
    }
    #[zbus(property)]
    fn chassis(&self) -> &str {
        "convertible"
    }
    #[zbus(property)]
    fn hardware_vendor(&self) -> &str {
        "Framework"
    }
    #[zbus(property)]
    fn hardware_model(&self) -> &str {
        "Laptop 13"
    }
}

impl FakeHostname {
    const PATH: &'static str = "/org/freedesktop/hostname1";

    pub async fn start(connection: &Connection) -> Self {
        let name = "from-hostnamed".to_owned();
        let server = connection.object_server();
        server.at(Self::PATH, Hostname { name }).await.unwrap();
        connection
            .request_name("org.freedesktop.hostname1")
            .await
            .unwrap();
        Self {
            connection: connection.clone(),
        }
    }

    pub async fn rename(&self, name: &str) {
        let server = self.connection.object_server();
        let object = server.interface::<_, Hostname>(Self::PATH).await.unwrap();
        let mut hostname = object.get_mut().await;
        hostname.name = name.to_owned();
        hostname
            .hostname_changed(object.signal_emitter())
            .await
            .unwrap();
    }
}
