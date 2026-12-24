//! The engine on a real Btrfs file system in an image file.
#![allow(clippy::unwrap_used, clippy::expect_used, clippy::panic)]

mod common;

use std::path::Path;

use common::{Disk, run};
use nexus_core::Error;
use nexus_recovery::snapshot::Kind;

fn read(path: &Path) -> String {
    std::fs::read_to_string(path).unwrap()
}

/// Skips the test where loop devices are not allowed.
macro_rules! disk {
    () => {
        match Disk::new() {
            Some(disk) => disk,
            None => return,
        }
    };
}

#[test]
fn a_restore_brings_back_the_system_and_keeps_personal_files() {
    let mut disk = disk!();
    let engine = disk.engine();
    std::fs::write(disk.root("etc/version"), "good").unwrap();
    let id = engine.create("before the test").unwrap();
    std::fs::write(disk.root("etc/version"), "broken").unwrap();
    std::fs::write(disk.root("home/letter"), "second").unwrap();

    engine.restore(&id).unwrap();
    let state = engine.refresh();
    assert_eq!(state.unsupported, "");
    assert_eq!(state.pending.as_ref(), Some(&id));
    assert!(disk.path("run/restore-pending").exists());
    assert_eq!(state.snapshots.len(), 2);
    let replaced = &state.snapshots[0];
    assert_eq!(replaced.kind, Kind::BeforeRestore);
    // The running system is still the broken one and can write.
    assert_eq!(read(&disk.root("etc/version")), "broken");
    std::fs::write(disk.root("etc/late"), "x").unwrap();
    assert!(!disk.top("@/etc/late").exists());

    disk.restart();
    assert_eq!(read(&disk.root("etc/version")), "good");
    assert_eq!(read(&disk.root("home/letter")), "second");
    std::fs::write(disk.root("etc/version"), "good and writable").unwrap();
    let state = engine.refresh();
    assert_eq!(state.pending, None);
    assert_eq!(state.snapshots.len(), 2);
    let kept = disk.top("@nexus-snapshots").join(replaced.id.as_str());
    assert_eq!(read(&kept.join("etc/version")), "broken");
    assert_eq!(read(&kept.join("etc/late")), "x");
    assert!(std::fs::write(kept.join("etc/late"), "y").is_err());

    // The restore can be undone in the same way.
    engine.restore(&replaced.id).unwrap();
    disk.restart();
    assert_eq!(read(&disk.root("etc/version")), "broken");
}

#[test]
fn a_cancelled_restore_changes_nothing() {
    let mut disk = disk!();
    let engine = disk.engine();
    std::fs::write(disk.root("etc/version"), "old").unwrap();
    let id = engine.create("").unwrap();
    std::fs::write(disk.root("etc/version"), "new").unwrap();
    assert!(matches!(engine.cancel_restore(), Err(Error::NotFound(_))));
    engine.restore(&id).unwrap();

    // Until the decision, nothing else may change.
    assert!(matches!(engine.restore(&id), Err(Error::Busy(_))));
    assert!(matches!(engine.create(""), Err(Error::Busy(_))));
    assert!(matches!(engine.create_for_update(), Err(Error::Busy(_))));
    for snapshot in engine.refresh().snapshots {
        assert!(matches!(engine.delete(&snapshot.id), Err(Error::Busy(_))));
    }

    engine.cancel_restore().unwrap();
    let state = engine.refresh();
    assert_eq!(state.pending, None);
    assert_eq!(state.snapshots.len(), 1);
    assert!(!disk.path("run/restore-pending").exists());
    disk.restart();
    assert_eq!(read(&disk.root("etc/version")), "new");
    assert_eq!(engine.refresh().snapshots.len(), 1);
}

#[test]
fn a_power_cut_right_after_the_request_starts_the_snapshot() {
    let mut disk = disk!();
    let engine = disk.engine();
    std::fs::write(disk.root("etc/version"), "good").unwrap();
    let id = engine.create("").unwrap();
    std::fs::write(disk.root("etc/version"), "broken").unwrap();
    engine.restore(&id).unwrap();
    disk.cut_power();
    assert_eq!(read(&disk.root("etc/version")), "good");
    let state = engine.refresh();
    assert_eq!(state.pending, None);
    assert_eq!(state.snapshots.len(), 2);
    assert_eq!(state.snapshots[0].kind, Kind::BeforeRestore);
}

#[test]
fn a_power_cut_before_the_exchange_leaves_the_old_system() {
    let mut disk = disk!();
    let engine = disk.engine();
    std::fs::write(disk.root("etc/version"), "old").unwrap();
    let id = engine.create("").unwrap();
    std::fs::write(disk.root("etc/version"), "new").unwrap();
    engine.restore(&id).unwrap();
    // Exchanging the names back gives what is on the disk before the exchange:
    // the metadata and the copy, but the old `@`.
    let replaced = engine.refresh().snapshots[0].id.clone();
    let copy = disk.top("@nexus-snapshots").join(replaced.as_str());
    let (root, aside) = (disk.top("@"), disk.top("aside"));
    std::fs::rename(&root, &aside).unwrap();
    std::fs::rename(&copy, &root).unwrap();
    std::fs::rename(&aside, &copy).unwrap();
    run("sync", &["--file-system", root.to_str().unwrap()]);
    disk.cut_power();
    assert_eq!(read(&disk.root("etc/version")), "new");
    let state = engine.refresh();
    assert_eq!(state.pending, None);
    assert_eq!(state.snapshots.len(), 1);
    assert_eq!(state.snapshots[0].id, id);
    assert!(!copy.exists());
}

#[test]
fn update_snapshots_are_limited_and_manual_ones_stay() {
    let disk = disk!();
    let engine = disk.engine();
    disk.config("KeepUpdateSnapshots=2\nUpdateIntervalSeconds=0\nMinFreeMiB=0\n");
    let manual = engine.create("keep me").unwrap();
    let made: Vec<_> = (0..4)
        .map(|_| engine.create_for_update().unwrap().unwrap())
        .collect();
    let ids = || -> Vec<_> {
        let snapshots = engine.refresh().snapshots;
        snapshots.into_iter().map(|snapshot| snapshot.id).collect()
    };
    assert_eq!(ids(), [made[3].clone(), made[2].clone(), manual.clone()]);

    // Little free space: only the new one stays.
    disk.config("KeepUpdateSnapshots=2\nUpdateIntervalSeconds=0\nMinFreeMiB=999999\n");
    let last = engine.create_for_update().unwrap().unwrap();
    assert_eq!(ids(), [last, manual]);

    // The steps of one update share a snapshot.
    disk.config("");
    assert_eq!(engine.create_for_update().unwrap(), None);
    assert_eq!(ids().len(), 2);
}

#[test]
fn deletes_snapshots_with_nested_subvolumes() {
    let mut disk = disk!();
    let engine = disk.engine();
    let nested = disk.root("etc/nested");
    run(
        "btrfs",
        &["-q", "subvolume", "create", nested.to_str().unwrap()],
    );
    let id = engine.create("").unwrap();
    engine.restore(&id).unwrap();
    disk.restart();
    let replaced = engine.refresh().snapshots[0].id.clone();
    for id in [&replaced, &id] {
        engine.delete(id).unwrap();
        assert!(matches!(engine.delete(id), Err(Error::NotFound(_))));
    }
    assert_eq!(engine.refresh().snapshots, []);
    let left: Vec<_> = std::fs::read_dir(disk.top("@nexus-snapshots"))
        .unwrap()
        .map(|entry| entry.unwrap().file_name())
        .collect();
    assert_eq!(left, ["grub.cfg"]);
}

#[test]
fn a_started_snapshot_can_replace_a_broken_system() {
    let mut disk = disk!();
    let engine = disk.engine();
    std::fs::write(disk.root("etc/version"), "good").unwrap();
    let id = engine.create("").unwrap();
    std::fs::write(disk.root("etc/version"), "broken").unwrap();
    let menu = read(&disk.top("@nexus-snapshots/grub.cfg"));
    assert!(menu.contains(&format!("nexus.snapshot={id}")), "{menu}");

    disk.start_snapshot(id.as_str());
    assert_eq!(read(&disk.root("etc/version")), "good");
    let state = engine.refresh();
    assert_eq!(state.unsupported, "");
    assert_eq!(state.snapshots.len(), 1);
    assert!(matches!(engine.create(""), Err(Error::NotAvailable(_))));
    assert!(matches!(engine.delete(&id), Err(Error::Busy(_))));
    engine.restore(&id).unwrap();

    disk.leave_snapshot();
    assert_eq!(read(&disk.root("etc/version")), "good");
    let snapshots = engine.refresh().snapshots;
    assert_eq!(snapshots[0].kind, Kind::BeforeRestore);
    let kept = disk.top("@nexus-snapshots").join(snapshots[0].id.as_str());
    assert_eq!(read(&kept.join("etc/version")), "broken");
}

#[test]
fn refuses_a_snapshot_that_would_not_start() {
    let disk = disk!();
    let engine = disk.engine();
    std::fs::remove_file(disk.root("boot/initrd.img-1")).unwrap();
    let id = engine.create("").unwrap();
    assert!(matches!(engine.restore(&id), Err(Error::Failed(_))));
    std::fs::write(disk.root("boot/initrd.img-1"), "x").unwrap();
    // The snapshot has it only when made afterwards.
    let id = engine.create("").unwrap();
    engine.restore(&id).unwrap();
}

#[test]
fn a_snapshot_without_metadata_stays_visible() {
    let disk = disk!();
    let engine = disk.engine();
    let id = engine.create("x").unwrap();
    let folder = disk.top("@nexus-snapshots");
    std::fs::remove_file(folder.join(format!("{id}.json"))).unwrap();
    // Files of an unfinished operation go.
    std::fs::write(folder.join("20200101-000000.json"), "{}").unwrap();
    std::fs::write(folder.join("grub.cfg.new"), "").unwrap();
    let snapshots = engine.refresh().snapshots;
    assert_eq!(snapshots.len(), 1);
    assert_eq!((&snapshots[0].id, snapshots[0].kind), (&id, Kind::Manual));
    assert!(!folder.join("20200101-000000.json").exists());
    assert!(!folder.join("grub.cfg.new").exists());
}
