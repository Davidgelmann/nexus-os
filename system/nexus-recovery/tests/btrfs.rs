//! The engine on a real Btrfs file system in an image file.
#![allow(clippy::unwrap_used, clippy::expect_used, clippy::panic)]

mod common;

use std::io::{BufRead, BufReader, Write};
use std::os::unix::fs::{MetadataExt, PermissionsExt, chown};
use std::path::Path;
use std::process::{Child, Command, Stdio};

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
    assert_eq!(state.booted.as_ref(), Some(&id));
    assert!(matches!(engine.create(""), Err(Error::NotAvailable(_))));
    assert!(matches!(engine.delete(&id), Err(Error::Busy(_))));
    engine.restore(&id).unwrap();

    disk.leave_snapshot();
    assert_eq!(read(&disk.root("etc/version")), "good");
    let state = engine.refresh();
    assert_eq!(state.booted, None);
    let snapshots = state.snapshots;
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

/// Another process with a lock like that of APT and dpkg.
struct Locked(Child);

impl Locked {
    fn new(path: &Path) -> Self {
        let code = "import fcntl, sys\n\
                    file = open(sys.argv[1], 'w')\n\
                    fcntl.lockf(file, fcntl.LOCK_EX)\n\
                    print('locked', flush=True)\n\
                    sys.stdin.read()";
        let mut child = Command::new("python3")
            .args(["-c", code])
            .arg(path)
            .stdin(Stdio::piped())
            .stdout(Stdio::piped())
            .spawn()
            .unwrap();
        let mut line = String::new();
        BufReader::new(child.stdout.take().unwrap())
            .read_line(&mut line)
            .unwrap();
        assert_eq!(line, "locked\n");
        Self(child)
    }
}

impl Drop for Locked {
    fn drop(&mut self) {
        let _ = self.0.kill();
        let _ = self.0.wait();
    }
}

#[test]
fn waits_for_package_changes_but_protects_updates() {
    let disk = disk!();
    let engine = disk.engine();
    std::fs::create_dir_all(disk.root("var/lib/dpkg")).unwrap();
    let id = engine.create("").unwrap();
    for name in ["lock-frontend", "lock"] {
        let lock = Locked::new(&disk.root("var/lib/dpkg").join(name));
        assert!(matches!(engine.create(""), Err(Error::Busy(_))), "{name}");
        assert!(matches!(engine.restore(&id), Err(Error::Busy(_))), "{name}");
        // The APT hook asks for this one.
        engine.create_for_update().unwrap();
        drop(lock);
    }
    assert!(!disk.path("run/restore-pending").exists());
    let state = engine.refresh();
    assert_eq!(state.pending, None);
    assert_eq!(state.snapshots.len(), 2);
    engine.create("").unwrap();
    engine.restore(&id).unwrap();
}

/// Makes every write of a file in the snapshots folder fail, as a full disk does.
fn block(disk: &Disk, name: &str) {
    let path = disk.top("@nexus-snapshots").join(format!("{name}.new"));
    std::fs::create_dir(path).unwrap();
}

#[test]
fn a_failed_repair_blocks_nothing() {
    let mut disk = disk!();
    let engine = disk.engine();
    let id = engine.create("").unwrap();
    engine.restore(&id).unwrap();
    let replaced = engine.refresh().snapshots[0].id.clone();
    disk.restart();
    block(&disk, &format!("{replaced}.json"));

    let state = engine.refresh();
    assert_eq!(state.unsupported, "");
    assert_eq!(state.pending, None);
    assert_eq!(state.snapshots.len(), 2);
    assert!(!disk.path("run/restore-pending").exists());
    assert!(matches!(engine.cancel_restore(), Err(Error::NotFound(_))));
    engine.create("").unwrap();
    engine.delete(&replaced).unwrap();
    assert_eq!(engine.refresh().snapshots.len(), 2);
}

#[test]
fn a_menu_that_cannot_be_written_hides_nothing() {
    let disk = disk!();
    let engine = disk.engine();
    let id = engine.create("").unwrap();
    block(&disk, "grub.cfg");
    let second = engine.create("").unwrap();
    let state = engine.refresh();
    assert_eq!(state.unsupported, "");
    assert_eq!(state.snapshots.len(), 2);
    assert!(!read(&disk.top("@nexus-snapshots/grub.cfg")).contains(&format!("nexus-{second}")));
    engine.delete(&id).unwrap();
}

/// Writes files until the disk is full.
fn fill(folder: &Path) {
    // Big ones fill the space for data, small ones that for metadata.
    for size in [4 << 20, 1 << 16, 1 << 10] {
        let content = vec![1; size];
        for number in 0.. {
            let written = std::fs::File::create(folder.join(format!("{size}-{number}"))).and_then(
                |mut file| {
                    file.write_all(&content)?;
                    if size > 1 << 10 || number % 256 == 0 {
                        file.sync_all()?;
                    }
                    Ok(())
                },
            );
            if let Err(error) = written {
                assert_eq!(error.kind(), std::io::ErrorKind::StorageFull);
                break;
            }
        }
    }
}

#[test]
fn a_full_disk_makes_room_for_the_update_snapshot() {
    let disk = disk!();
    let engine = disk.engine();
    disk.config("UpdateIntervalSeconds=0\nMinFreeMiB=0\n");
    // Something that only the oldest snapshot has, so that removing it helps.
    let old = disk.root("old");
    std::fs::write(&old, vec![1; 16 << 20]).unwrap();
    let first = engine.create_for_update().unwrap().unwrap();
    std::fs::remove_file(&old).unwrap();
    let second = engine.create_for_update().unwrap().unwrap();
    fill(&disk.root("home"));
    let error = engine.create("").unwrap_err();
    assert!(error.message().contains("No space left"), "{error}");
    let state = engine.refresh();
    assert_eq!((state.unsupported.as_str(), state.snapshots.len()), ("", 2));

    let third = engine.create_for_update().unwrap().unwrap();
    let ids: Vec<_> = engine
        .refresh()
        .snapshots
        .into_iter()
        .map(|snapshot| snapshot.id)
        .collect();
    assert_eq!(ids, [third, second]);
    assert!(!ids.contains(&first));
}

#[test]
fn a_wrong_clock_does_not_remove_the_new_snapshot() {
    let disk = disk!();
    let engine = disk.engine();
    disk.config("KeepUpdateSnapshots=1\nUpdateIntervalSeconds=0\nMinFreeMiB=0\n");
    let old = engine.create_for_update().unwrap().unwrap();
    // The clock was in the future when it was made.
    let metadata = disk.top("@nexus-snapshots").join(format!("{old}.json"));
    let created = engine.refresh().snapshots[0].created.to_string();
    let text = read(&metadata).replace(&created, "9000000000");
    std::fs::write(&metadata, text).unwrap();
    let new = engine.create_for_update().unwrap().unwrap();
    let snapshots = engine.refresh().snapshots;
    assert_eq!(snapshots.len(), 1);
    assert_eq!(snapshots[0].id, new);
}

#[test]
fn a_restored_system_has_folders_in_place_of_subvolumes() {
    let mut disk = disk!();
    let engine = disk.engine();
    let create = |path: &Path| {
        run(
            "btrfs",
            &["-q", "subvolume", "create", path.to_str().unwrap()],
        );
    };
    std::fs::create_dir_all(disk.root("var/lib")).unwrap();
    let (kept, gone) = (disk.root("var/lib/kept"), disk.root("var/lib/gone"));
    create(&kept);
    create(&gone);
    std::fs::write(kept.join("file"), "x").unwrap();
    chown(&kept, Some(123), Some(456)).unwrap();
    std::fs::set_permissions(&kept, std::fs::Permissions::from_mode(0o1770)).unwrap();
    let id = engine.create("").unwrap();
    // Nothing tells the owner of this one any more.
    run(
        "btrfs",
        &["-q", "subvolume", "delete", gone.to_str().unwrap()],
    );
    engine.restore(&id).unwrap();
    let replaced = engine.refresh().snapshots[0].id.clone();
    disk.restart();

    let metadata = std::fs::metadata(&kept).unwrap();
    assert_eq!((metadata.uid(), metadata.gid()), (123, 456));
    assert_eq!(metadata.mode() & 0o7777, 0o1770);
    assert_eq!(std::fs::metadata(&gone).unwrap().mode() & 0o7777, 0o755);
    for folder in [&kept, &gone] {
        assert!(!folder.join("file").exists());
        std::fs::write(folder.join("new"), "x").unwrap();
    }
    // The content stays in the replaced system.
    let aside = disk.top("@nexus-snapshots").join(replaced.as_str());
    assert_eq!(read(&aside.join("var/lib/kept/file")), "x");
}
