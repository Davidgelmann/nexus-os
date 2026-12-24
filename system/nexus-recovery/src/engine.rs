//! Making, listing, deleting and restoring snapshots.
//!
//! Every operation mounts the top level, first repairs what an interrupted
//! operation left behind, does one thing and unmounts. All of it blocks.
//!
//! A restore is one step that cannot be cut in half: the names of `@` and of a
//! prepared writable copy of the snapshot are exchanged. Linux keeps the
//! mounted root file system when its subvolume gets another name, so the
//! running system goes on in the replaced one until the restart.

use std::fs::File;
use std::io::Write;
use std::path::{Path, PathBuf};
use std::time::{SystemTime, UNIX_EPOCH};

use nexus_core::{Error, Result};
use rustix::fs::{CWD, RenameFlags, renameat_with};

use crate::config::Config;
use crate::host::{Host, read_optional};
use crate::layout::{self, Layout, Running};
use crate::snapshot::{Id, Kind, Restore, Snapshot, check_description};
use crate::top::Top;
use crate::{btrfs, dpkg, grub, nested};

/// What clients see.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct State {
    /// Empty when snapshots work here.
    pub unsupported: String,
    /// Newest first.
    pub snapshots: Vec<Snapshot>,
    pub pending: Option<Id>,
    /// The snapshot that runs now, when it was chosen in the GRUB menu.
    pub booted: Option<Id>,
}

#[derive(Clone, Debug)]
pub struct Engine {
    host: Host,
}

impl Engine {
    pub fn new(host: Host) -> Self {
        Self { host }
    }

    /// Reads the present state, after repairs and an update of the GRUB menu.
    pub fn refresh(&self) -> State {
        let layout = match self.layout() {
            Ok(layout) => layout,
            Err(error) => {
                return State {
                    unsupported: error.message(),
                    ..State::default()
                };
            }
        };
        let booted = booted(&layout.running);
        match self.open(layout).and_then(|open| open.state()) {
            Ok(state) => state,
            Err(error) => {
                tracing::error!(%error, "cannot read the snapshots");
                State {
                    unsupported: format!("The snapshots cannot be read: {}.", error.message()),
                    booted,
                    ..State::default()
                }
            }
        }
    }

    /// Fails with the reason when snapshots do not work on this computer.
    pub fn check_supported(&self) -> Result<()> {
        self.layout().map(drop)
    }

    fn layout(&self) -> Result<Layout> {
        let layout = layout::detect(&self.host).map_err(Error::NotAvailable)?;
        btrfs::check_program()?;
        Ok(layout)
    }

    fn open(&self, layout: Layout) -> Result<Open<'_>> {
        let open = Open {
            host: &self.host,
            top: Top::open(&self.host, &layout)?,
            running: layout.running,
            boot: self.host.read_boot_id()?,
        };
        open.repair()?;
        Ok(open)
    }

    /// Runs `work` and then brings the GRUB menu up to date.
    fn change<T>(&self, work: impl FnOnce(&Open<'_>) -> Result<T>) -> Result<T> {
        let open = self.open(self.layout()?)?;
        let result = work(&open);
        // The change itself counts. The next operation repeats a failed update.
        if let Err(error) = open.state() {
            tracing::error!(%error, "cannot read the snapshots after the change");
        }
        result
    }

    /// Makes a snapshot that a person asked for.
    pub fn create(&self, description: &str) -> Result<Id> {
        check_description(description)?;
        self.change(|open| {
            dpkg::check_idle(&self.host)?;
            open.create(Kind::Manual, description)
        })
    }

    /// Makes a snapshot before an update and removes old ones. `None` when the
    /// last one was made for the same update. APT holds the lock of dpkg then,
    /// but has not changed anything yet.
    pub fn create_for_update(&self) -> Result<Option<Id>> {
        let config = Config::parse(&read_optional(&self.host.config()));
        self.change(|open| {
            if let Some(newest) = open.list()?.first()
                && newest.kind == Kind::Update
                && (0..i64::try_from(config.update_interval).unwrap_or(i64::MAX))
                    .contains(&(now() - newest.created))
            {
                return Ok(None);
            }
            let id = match open.create(Kind::Update, "") {
                Err(error) if is_disk_full(&error) => {
                    tracing::warn!(%error, "the disk is full, keeping one old update snapshot");
                    open.prune(1, None)?;
                    btrfs::wait_for_space(open.top.path())?;
                    // Btrfs uses freed space only after it has written that.
                    open.top.sync()?;
                    open.create(Kind::Update, "")?
                }
                result => result?,
            };
            // After the new one exists, so that there is always one.
            if let Err(error) = open.prune_after(&id, &config) {
                tracing::warn!(%error, "cannot remove old snapshots");
            }
            Ok(Some(id))
        })
    }

    pub fn delete(&self, id: &Id) -> Result<()> {
        self.change(|open| {
            open.find(id)?;
            if open.in_use(id)? {
                return Err(Error::Busy(
                    "this snapshot is in use until the restart".into(),
                ));
            }
            open.remove(id)
        })
    }

    /// Makes the next start use a copy of the snapshot.
    pub fn restore(&self, id: &Id) -> Result<()> {
        self.change(|open| open.restore(id))
    }

    pub fn cancel_restore(&self) -> Result<()> {
        self.change(|open| {
            let (snapshot, _) = open
                .pending()?
                .ok_or_else(|| Error::NotFound("no restore is waiting".into()))?;
            open.exchange(&snapshot.id)?;
            // What is left is the unused copy, which this recognizes.
            open.repair()
        })
    }
}

/// The mounted top level during one operation.
#[derive(Debug)]
struct Open<'a> {
    host: &'a Host,
    top: Top,
    running: Running,
    boot: String,
}

impl Open<'_> {
    fn subvolume(&self, id: &Id) -> PathBuf {
        self.top.snapshots().join(id.as_str())
    }

    fn metadata(&self, id: &Id) -> PathBuf {
        self.top.snapshots().join(format!("{id}.json"))
    }

    /// Finishes or undoes what a crash or a restart interrupted. What fails, for
    /// example on a full disk, waits for the next operation: [`Self::list`]
    /// shows the right state without it, and deleting has to stay possible.
    fn repair(&self) -> Result<()> {
        for entry in std::fs::read_dir(self.top.snapshots())? {
            let name = entry?.file_name();
            let Some(name) = name.to_str() else { continue };
            // Metadata is written first, so it can be alone but not missing.
            let alone = name
                .strip_suffix(".json")
                .and_then(|id| Id::parse(id).ok())
                .is_some_and(|id| !self.subvolume(&id).exists());
            if alone || name.ends_with(".new") {
                tracing::info!(name, "removing an unfinished file");
                if let Err(error) = std::fs::remove_file(self.top.snapshots().join(name)) {
                    tracing::error!(name, %error, "cannot remove an unfinished file");
                }
            }
        }
        for snapshot in self.read()? {
            let id = snapshot.id.clone();
            if let Err(error) = self.repair_restore(snapshot) {
                tracing::error!(%id, %error, "cannot finish a restore");
            }
        }
        Ok(())
    }

    fn repair_restore(&self, mut snapshot: Snapshot) -> Result<()> {
        let Some(restore) = &snapshot.restore else {
            return Ok(());
        };
        if !self.is_exchanged(&snapshot.id, restore)? {
            tracing::info!(id = %snapshot.id, "removing the copy of an unfinished or cancelled restore");
            self.remove(&snapshot.id)?;
        } else if restore.boot != self.boot {
            // The computer has restarted. From now on this is a snapshot like
            // all others.
            tracing::info!(id = %snapshot.id, from = %restore.from, "the restore is complete");
            btrfs::set_read_only(&self.subvolume(&snapshot.id), true)?;
            snapshot.restore = None;
            self.write_metadata(&snapshot)?;
        }
        Ok(())
    }

    /// Whether the replaced system is in the place of the snapshot `id`.
    fn is_exchanged(&self, id: &Id, restore: &Restore) -> Result<bool> {
        Ok(btrfs::subvolume_uuid(&self.subvolume(id))? == restore.replaced)
    }

    /// The snapshots, newest first. Only one that waits for the restart has a
    /// restore record, even if [`Self::repair`] could not write to the disk.
    fn list(&self) -> Result<Vec<Snapshot>> {
        let mut snapshots = Vec::new();
        for mut snapshot in self.read()? {
            if let Some(restore) = &snapshot.restore {
                // The copy of a restore that did not happen is not a snapshot.
                if !self.is_exchanged(&snapshot.id, restore)? {
                    continue;
                }
                if restore.boot != self.boot {
                    snapshot.restore = None;
                }
            }
            snapshots.push(snapshot);
        }
        Ok(snapshots)
    }

    /// The snapshots as they are on the disk, newest first.
    fn read(&self) -> Result<Vec<Snapshot>> {
        let mut snapshots = Vec::new();
        for entry in std::fs::read_dir(self.top.snapshots())? {
            let entry = entry?;
            let id = entry.file_name().to_str().and_then(|id| Id::parse(id).ok());
            let (Some(id), true) = (id, entry.file_type()?.is_dir()) else {
                continue;
            };
            let text = read_optional(&self.metadata(&id));
            snapshots.push(Snapshot::from_json(id.clone(), &text).unwrap_or_else(|| {
                tracing::warn!(%id, "the snapshot has no valid metadata");
                let created = entry
                    .metadata()
                    .and_then(|metadata| metadata.modified())
                    .map_or(0, unix_time);
                Snapshot::unknown(id, created)
            }));
        }
        snapshots.sort_by(|a, b| (b.created, b.id.sort_key()).cmp(&(a.created, a.id.sort_key())));
        Ok(snapshots)
    }

    fn state(&self) -> Result<State> {
        let snapshots = self.list()?;
        let pending = self.pending()?.map(|(_, from)| from);
        let flag = self.host.pending_flag();
        match (&pending, flag.exists()) {
            (Some(_), false) => self.mark_pending()?,
            (None, true) => std::fs::remove_file(flag)?,
            _ => {}
        }
        // The snapshots are right without it. The next operation tries again.
        if let Err(error) = self.update_menu(&snapshots) {
            tracing::error!(%error, "cannot update the GRUB menu");
        }
        Ok(State {
            unsupported: String::new(),
            snapshots,
            pending,
            booted: booted(&self.running),
        })
    }

    fn update_menu(&self, snapshots: &[Snapshot]) -> Result<()> {
        let uuid = btrfs::file_system_uuid(self.top.path())?;
        let menu = grub::menu(&uuid, &self.top.snapshots(), snapshots);
        let path = self.top.snapshots().join(grub::MENU);
        if read_optional(&path) != menu {
            write_file(&path, &menu)?;
        }
        Ok(())
    }

    fn find(&self, id: &Id) -> Result<Snapshot> {
        self.list()?
            .into_iter()
            .find(|snapshot| snapshot.id == *id)
            .ok_or_else(|| Error::NotFound(format!("there is no snapshot {id}")))
    }

    /// The replaced system and the ID of the snapshot that takes its place.
    fn pending(&self) -> Result<Option<(Snapshot, Id)>> {
        Ok(self.list()?.into_iter().find_map(|snapshot| {
            let from = snapshot.restore.as_ref()?.from.clone();
            Some((snapshot, from))
        }))
    }

    fn in_use(&self, id: &Id) -> Result<bool> {
        let pending = self
            .pending()?
            .is_some_and(|(replaced, from)| replaced.id == *id || from == *id);
        Ok(pending || self.running == Running::Snapshot(id.clone()))
    }

    fn new_id(&self, time: i64) -> Result<Id> {
        let mut taken = Vec::new();
        for entry in std::fs::read_dir(self.top.snapshots())? {
            let name = entry?.file_name();
            taken.extend(name.to_str().and_then(|name| Id::parse(name).ok()));
        }
        Id::new(time, &taken)
    }

    fn create(&self, kind: Kind, description: &str) -> Result<Id> {
        if self.pending()?.is_some() {
            return Err(Error::Busy(
                "a restore waits for the restart, and changes made now will not stay".into(),
            ));
        }
        if self.running != Running::System {
            return Err(Error::NotAvailable(
                "a snapshot is running, not the installed system".into(),
            ));
        }
        let created = now();
        let snapshot = Snapshot {
            id: self.new_id(created)?,
            created,
            kind,
            description: description.to_owned(),
            kernel: self.host.kernel.clone(),
            restore: None,
        };
        self.write_metadata(&snapshot)?;
        let target = self.subvolume(&snapshot.id);
        if let Err(error) = btrfs::snapshot(&self.top.root(), &target, true) {
            let _ = std::fs::remove_file(self.metadata(&snapshot.id));
            return Err(error);
        }
        tracing::info!(id = %snapshot.id, kind = kind.as_str(), "snapshot made");
        Ok(snapshot.id)
    }

    fn remove(&self, id: &Id) -> Result<()> {
        let subvolume = self.subvolume(id);
        // Subvolumes inside a read-only one cannot be deleted. Without them it
        // works anyway, and a full disk must not prevent it.
        if let Err(error) = btrfs::set_read_only(&subvolume, false) {
            tracing::warn!(%id, %error, "cannot make the snapshot writable");
        }
        btrfs::delete(&subvolume)?;
        let metadata = self.metadata(id);
        if metadata.exists() {
            std::fs::remove_file(metadata)?;
        }
        tracing::info!(%id, "snapshot removed");
        Ok(())
    }

    /// Removes old update snapshots after `new` was made.
    fn prune_after(&self, new: &Id, config: &Config) -> Result<()> {
        let space = rustix::fs::statvfs(self.top.path()).map_err(std::io::Error::from)?;
        let free = space.f_bavail.saturating_mul(space.f_frsize) / (1024 * 1024);
        let keep = if free < config.min_free_mib {
            tracing::warn!(
                free_mib = free,
                "little space is free, keeping one update snapshot"
            );
            1
        } else {
            config.keep_updates
        };
        self.prune(keep.saturating_sub(1), Some(new))
    }

    /// Keeps the newest `keep` update snapshots, and `new` in any case: after a
    /// change of the clock it may not look like the newest.
    fn prune(&self, keep: usize, new: Option<&Id>) -> Result<()> {
        let updates = self.list()?;
        let updates = updates
            .iter()
            .filter(|snapshot| snapshot.kind == Kind::Update && Some(&snapshot.id) != new);
        for snapshot in updates.skip(keep) {
            if !self.in_use(&snapshot.id)? {
                self.remove(&snapshot.id)?;
            }
        }
        Ok(())
    }

    fn restore(&self, id: &Id) -> Result<()> {
        if self.pending()?.is_some() {
            return Err(Error::Busy(
                "another restore already waits for the restart".into(),
            ));
        }
        dpkg::check_idle(self.host)?;
        let chosen = self.find(id)?;
        let source = self.subvolume(id);
        if grub::kernel(&source.join("boot"), &chosen.kernel).is_none() {
            return Err(Error::Failed(
                "the snapshot has no kernel, so it would not start".into(),
            ));
        }
        if !layout::fstab_selects_root(&read_optional(&source.join("etc/fstab"))) {
            return Err(Error::Failed(
                "the snapshot was made with another disk layout".into(),
            ));
        }
        let created = now();
        let replaced = Snapshot {
            id: self.new_id(created)?,
            created,
            kind: Kind::BeforeRestore,
            description: String::new(),
            // A running snapshot says nothing about the installed kernel.
            kernel: match self.running {
                Running::System => self.host.kernel.clone(),
                _ => String::new(),
            },
            restore: Some(Restore {
                from: id.clone(),
                replaced: btrfs::subvolume_uuid(&self.top.root())?,
                boot: self.boot.clone(),
            }),
        };
        // Until the exchange, a crash leaves only a copy that `repair` removes.
        self.write_metadata(&replaced)?;
        let prepared = btrfs::snapshot(&source, &self.subvolume(&replaced.id), false)
            .and_then(|()| nested::replace(&self.subvolume(&replaced.id), &self.top.root()))
            // The hook has to refuse updates from here on.
            .and_then(|()| self.mark_pending())
            // APT takes its lock before it runs the hook. So either the hook
            // sees the mark, or this sees the lock.
            .and_then(|()| dpkg::check_idle(self.host))
            .and_then(|()| self.exchange(&replaced.id));
        if prepared.is_err() {
            // This also handles a failure after the exchange, which then stands.
            self.repair()?;
        }
        prepared?;
        tracing::info!(%id, before = %replaced.id, "the next start uses the snapshot");
        Ok(())
    }

    fn mark_pending(&self) -> Result<()> {
        File::create(self.host.pending_flag())?;
        Ok(())
    }

    /// Swaps the names of `@` and of a subvolume in the snapshots folder. Btrfs
    /// does it in one transaction, so there is an `@` at any moment.
    fn exchange(&self, id: &Id) -> Result<()> {
        self.top.sync()?;
        let (root, other) = (self.top.root(), self.subvolume(id));
        renameat_with(CWD, &root, CWD, &other, RenameFlags::EXCHANGE)
            .map_err(|error| Error::Failed(format!("cannot exchange the subvolumes: {error}")))?;
        self.top.sync()
    }

    fn write_metadata(&self, snapshot: &Snapshot) -> Result<()> {
        write_file(&self.metadata(&snapshot.id), &snapshot.to_json())
    }
}

/// Replaces a file so that a crash leaves the old or the new content.
fn write_file(path: &Path, content: &str) -> Result<()> {
    let mut name = path.as_os_str().to_owned();
    name.push(".new");
    let new = PathBuf::from(name);
    let written = File::create(&new)
        .and_then(|mut file| {
            file.write_all(content.as_bytes())?;
            file.sync_all()
        })
        .and_then(|()| std::fs::rename(&new, path));
    if written.is_err() {
        let _ = std::fs::remove_file(&new);
    }
    Ok(written?)
}

fn booted(running: &Running) -> Option<Id> {
    match running {
        Running::Snapshot(id) => Some(id.clone()),
        Running::System | Running::Replaced => None,
    }
}

/// `btrfs` only gives a text, which is the same as that of the C library.
fn is_disk_full(error: &Error) -> bool {
    error.message().contains("No space left on device")
}

fn now() -> i64 {
    unix_time(SystemTime::now())
}

fn unix_time(time: SystemTime) -> i64 {
    time.duration_since(UNIX_EPOCH)
        .ok()
        .and_then(|time| i64::try_from(time.as_secs()).ok())
        .unwrap_or(0)
}
