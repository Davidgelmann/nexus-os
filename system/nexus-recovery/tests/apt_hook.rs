//! The script that APT runs, with a systemctl that the test controls.
#![allow(clippy::unwrap_used, clippy::expect_used, clippy::panic)]

use std::path::Path;
use std::process::{Command, Output};

/// Runs the hook with `/run` in `folder`. `systemctl` is the text of the script
/// that stands for the program.
fn hook(folder: &Path, systemctl: &str) -> Output {
    let run = folder.join("run");
    std::fs::create_dir_all(run.join("systemd/system")).unwrap();
    std::fs::create_dir_all(run.join("nexus-recovery")).unwrap();
    let hook = include_str!("../data/apt-hook").replace("/run/", &format!("{}/", run.display()));
    let script = format!("systemctl() {{ {systemctl}; }}\n{hook}");
    Command::new("sh").args(["-c", &script]).output().unwrap()
}

#[test]
fn an_update_goes_on_even_without_a_snapshot() {
    let folder = tempfile::tempdir().unwrap();
    let output = hook(folder.path(), "true");
    assert!(
        output.status.success() && output.stderr.is_empty(),
        "{output:?}"
    );
    let output = hook(folder.path(), "false");
    assert!(output.status.success(), "{output:?}");
    assert!(String::from_utf8_lossy(&output.stderr).contains("The update continues"));
}

#[test]
fn a_restore_requested_meanwhile_stops_the_update() {
    for result in ["true", "false"] {
        let folder = tempfile::tempdir().unwrap();
        let flag = folder.path().join("run/nexus-recovery/restore-pending");
        let request = format!("touch '{}'; {result}", flag.display());
        for systemctl in [request.as_str(), "echo started >&2"] {
            // The second time the mark is there from the beginning.
            let output = hook(folder.path(), systemctl);
            assert_eq!(output.status.code(), Some(1), "{output:?}");
            let message = String::from_utf8_lossy(&output.stderr);
            assert!(message.contains("will be restored"), "{message}");
            assert!(
                !message.contains("continues") && !message.contains("started"),
                "{message}"
            );
        }
    }
}
