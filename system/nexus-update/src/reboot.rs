//! Watches the file that says that the system needs a restart.

use std::path::Path;

use futures_util::{Stream, StreamExt, future};
use inotify::{Inotify, WatchMask};
use nexus_core::{Error, Result};

/// Yields each time the file appears or goes. The folder has to exist.
pub fn changes(file: &Path) -> Result<impl Stream<Item = ()> + Send + use<>> {
    let (Some(folder), Some(name)) = (file.parent(), file.file_name()) else {
        return Err(Error::InvalidArgument(format!(
            "{} is no file",
            file.display()
        )));
    };
    let name = name.to_owned();
    let inotify = Inotify::init()?;
    inotify.watches().add(
        folder,
        WatchMask::CREATE | WatchMask::DELETE | WatchMask::MOVED_TO | WatchMask::MOVED_FROM,
    )?;
    let events = inotify.into_event_stream([0u8; 4096])?;
    Ok(events.filter_map(move |event| {
        // After an error, such as lost events, look at the file as well.
        let ours = event.map_or(true, |event| {
            event.name.is_none_or(|changed| changed == name)
        });
        future::ready(ours.then_some(()))
    }))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[tokio::test]
    async fn sees_only_its_file() {
        let folder = tempfile::tempdir().unwrap();
        let file = folder.path().join("reboot-required");
        let mut changes = std::pin::pin!(changes(&file).unwrap());
        std::fs::write(folder.path().join("other"), "").unwrap();
        std::fs::write(&file, "").unwrap();
        changes.next().await.unwrap();
        std::fs::remove_file(&file).unwrap();
        changes.next().await.unwrap();
        assert!(super::changes(Path::new("/nonexistent/file")).is_err());
    }
}
