//! The real `nexus-services` on private buses, without any system service.
// clippy.toml allows this only inside of test functions, not in their helpers.
#![allow(clippy::unwrap_used, clippy::expect_used, clippy::panic)]

use std::path::Path;
use std::process::Command;

use nexus_core::bus::{ROOT_PATH, SERVICE};
use nexus_core::testing::{Process, TestBuses, assert_contract, eventually, wait_for_name};
use tempfile::TempDir;

/// Starts the program with folders of its own, so that it neither sees nor
/// changes anything of the person who runs the test.
fn start(buses: &TestBuses, root: &TempDir) -> Process {
    let folder = |name: &str| {
        let path = root.path().join(name);
        std::fs::create_dir_all(&path).unwrap();
        path
    };
    let child = Command::new(env!("CARGO_BIN_EXE_nexus-services"))
        .env("DBUS_SESSION_BUS_ADDRESS", buses.session_address())
        .env("DBUS_SYSTEM_BUS_ADDRESS", buses.system_address())
        .env("HOME", folder("home"))
        .env("XDG_RUNTIME_DIR", folder("runtime"))
        .env("FLATPAK_USER_DIR", folder("flatpak-user"))
        .env("FLATPAK_SYSTEM_DIR", folder("flatpak-system"))
        .env("FLATPAK_CONFIG_DIR", folder("flatpak-config"))
        .env_remove("XDG_CONFIG_HOME")
        .env_remove("XDG_CACHE_HOME")
        .env_remove("XDG_DATA_HOME")
        .env_remove("XDG_STATE_HOME")
        // The log belongs to the output of the test.
        .env_remove("JOURNAL_STREAM")
        .spawn()
        .unwrap();
    Process(child)
}

#[tokio::test]
async fn offers_every_interface_of_the_contract() {
    let buses = TestBuses::start();
    let root = tempfile::tempdir().unwrap();
    let _services = start(&buses, &root);
    let client = buses.client().await;
    wait_for_name(&client, SERVICE).await;

    let folder = Path::new(env!("CARGO_MANIFEST_DIR")).join("../interfaces");
    let mut checked = 0;
    for entry in std::fs::read_dir(folder).unwrap() {
        let file = entry.unwrap().path();
        let name = file.file_name().unwrap().to_str().unwrap();
        // The recovery service is a program of its own on the system bus.
        let Some(object) = name
            .strip_prefix(SERVICE)
            .and_then(|rest| rest.strip_prefix('.'))
            .and_then(|rest| rest.strip_suffix(".xml"))
        else {
            continue;
        };
        let xml = std::fs::read_to_string(&file).unwrap();
        assert_contract(&client, SERVICE, &format!("{ROOT_PATH}/{object}"), &xml).await;
        checked += 1;
    }
    assert!(checked >= 8, "only {checked} interfaces were found");
}

#[tokio::test]
async fn fails_when_the_system_bus_goes_away() {
    let mut buses = TestBuses::start();
    let root = tempfile::tempdir().unwrap();
    let services = std::sync::Mutex::new(start(&buses, &root));
    wait_for_name(&buses.client().await, SERVICE).await;
    let exit = || services.lock().unwrap().0.try_wait().unwrap();
    assert_eq!(exit(), None);
    buses.stop_system_bus();
    eventually("the end of the program", async || exit().is_some()).await;
    assert_eq!(exit().unwrap().code(), Some(1));
}
