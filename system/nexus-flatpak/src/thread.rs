//! Runs blocking libflatpak work on threads of its own.

use libflatpak::glib;
use nexus_core::{Error, Result};
use tokio::sync::oneshot;

/// Runs `work` on a new thread and waits for its result. libflatpak can block
/// for minutes, so it must never run on the threads that serve D-Bus.
pub async fn run<T: Send + 'static>(
    name: &str,
    work: impl FnOnce() -> T + Send + 'static,
) -> Result<T> {
    let (sender, receiver) = oneshot::channel();
    std::thread::Builder::new()
        .name(name.to_owned())
        .spawn(move || {
            // An own main context keeps GLib callbacks of parallel work apart.
            let result = glib::MainContext::new().with_thread_default(work);
            if let Ok(result) = result {
                // The caller may have given up.
                let _ = sender.send(result);
            }
        })?;
    receiver
        .await
        .map_err(|_| Error::Failed("the Flatpak thread stopped unexpectedly".into()))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[tokio::test]
    async fn returns_the_result_and_survives_a_panic() {
        assert_eq!(run("test", || 7).await, Ok(7));
        let failed = run("test", || panic!("on purpose")).await;
        assert!(matches!(failed, Err(Error::Failed(_))));
    }
}
