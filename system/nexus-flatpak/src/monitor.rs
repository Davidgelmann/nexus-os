//! Notices changes that other programs make to the installation.

use std::path::Path;
use std::sync::Arc;
use std::sync::atomic::{AtomicBool, Ordering};

use libflatpak::prelude::*;
use libflatpak::{gio, glib};
use nexus_core::{Error, Result};
use tokio::sync::{Notify, oneshot};

/// Watches until it is dropped.
#[derive(Debug)]
pub struct Monitor {
    context: glib::MainContext,
    stop: Arc<AtomicBool>,
}

impl Drop for Monitor {
    fn drop(&mut self) {
        self.stop.store(true, Ordering::Release);
        self.context.wakeup();
    }
}

impl Monitor {
    /// Calls `changed` after changes in the installation at `path`.
    ///
    /// Flatpak touches `.changed` after each change of applications and remotes.
    /// The configuration is watched for `ostree` and administrators. If the
    /// folder does not exist yet, GLib looks for it every few seconds.
    pub async fn start(path: &Path, changed: Arc<Notify>) -> Result<Self> {
        let files = [path.join(".changed"), path.join("repo/config")];
        let (sender, receiver) = oneshot::channel();
        std::thread::Builder::new()
            .name("flatpak-monitor".into())
            .spawn(move || {
                let context = glib::MainContext::new();
                let watched = context.with_thread_default(|| {
                    let monitors = files.iter().map(|file| {
                        let monitor = gio::File::for_path(file)
                            .monitor_file(gio::FileMonitorFlags::NONE, gio::Cancellable::NONE)?;
                        let changed = changed.clone();
                        monitor.connect_changed(move |_, _, _, _| changed.notify_one());
                        Ok(monitor)
                    });
                    let monitors = match monitors.collect::<std::result::Result<Vec<_>, _>>() {
                        Ok(monitors) => monitors,
                        Err(error) => {
                            let _ = sender.send(Err(crate::error::from_glib(&error)));
                            return;
                        }
                    };
                    let stop = Arc::new(AtomicBool::new(false));
                    // If nobody waits any more, this drops it, which sets `stop`.
                    let _ = sender.send(Ok(Self {
                        context: context.clone(),
                        stop: stop.clone(),
                    }));
                    while !stop.load(Ordering::Acquire) {
                        context.iteration(true);
                    }
                    drop(monitors);
                });
                if let Err(error) = watched {
                    tracing::error!(%error, "cannot watch the Flatpak installation");
                }
            })?;
        receiver
            .await
            .map_err(|_| Error::Failed("cannot watch the Flatpak installation".into()))?
    }
}

#[cfg(test)]
mod tests {
    use std::time::Duration;

    use super::*;

    #[tokio::test]
    async fn notices_changes_and_new_files() {
        let folder = tempfile::tempdir().unwrap();
        let changed = Arc::new(Notify::new());
        let _monitor = Monitor::start(folder.path(), changed.clone())
            .await
            .unwrap();
        for content in ["first", "second"] {
            std::fs::write(folder.path().join(".changed"), content).unwrap();
            tokio::time::timeout(Duration::from_secs(10), changed.notified())
                .await
                .expect(content);
        }
    }
}
