//! Passwords must not reach the log, not even with every message turned on. The
//! log is global, so this test has a program of its own.
#![allow(clippy::unwrap_used, clippy::expect_used, clippy::panic)]

mod common;

use std::io;
use std::sync::{Arc, Mutex};

use common::{PASSWORD, Setup, WPA2, assert_error};

#[derive(Clone, Default)]
struct Log(Arc<Mutex<Vec<u8>>>);

impl io::Write for Log {
    fn write(&mut self, bytes: &[u8]) -> io::Result<usize> {
        self.0.lock().unwrap().extend_from_slice(bytes);
        Ok(bytes.len())
    }

    fn flush(&mut self) -> io::Result<()> {
        Ok(())
    }
}

#[tokio::test]
async fn passwords_are_not_logged() {
    let log = Log::default();
    let writer = log.clone();
    tracing_subscriber::fmt()
        .with_max_level(tracing::Level::TRACE)
        .with_ansi(false)
        .with_writer(move || writer.clone())
        .init();
    let setup = Setup::new(&format!(r#"{{"Passwords": {{"Home": "{PASSWORD}"}}}}"#)).await;
    setup.add_access_point("ap1", "Home", 70, WPA2).await;
    let wrong = "wrong password";
    let network = &setup.network;
    assert_error(
        network.connect_wifi("Home", wrong, false).await,
        "InvalidArgument",
    );
    network.connect_wifi("Home", PASSWORD, false).await.unwrap();
    network.connect_wifi("Home", PASSWORD, false).await.unwrap();

    let log = String::from_utf8(log.0.lock().unwrap().clone()).unwrap();
    assert!(log.contains("joining a Wi-Fi network"), "{log}");
    assert!(!log.contains(PASSWORD));
    assert!(!log.contains(wrong));
}
