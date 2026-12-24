//! Runs the tools that services read from.

use std::ffi::OsStr;
use std::path::Path;
use std::process::{Output, Stdio};
use std::time::Duration;

use tokio::process::Command;

use crate::{Error, Result};

/// Runs a program without a shell and without input, and stops it after
/// `limit`. The output is in English.
pub async fn output(
    program: &Path,
    arguments: &[impl AsRef<OsStr>],
    limit: Duration,
) -> Result<Output> {
    let name = program.display();
    let output = Command::new(program)
        .args(arguments)
        .env("LC_ALL", "C.UTF-8")
        .stdin(Stdio::null())
        .kill_on_drop(true)
        .output();
    match tokio::time::timeout(limit, output).await {
        Err(_) => Err(Error::Failed(format!("{name} took too long"))),
        Ok(Err(error)) if error.kind() == std::io::ErrorKind::NotFound => {
            Err(Error::NotAvailable(format!("{name} is not installed")))
        }
        Ok(Err(error)) => Err(Error::Failed(format!("cannot run {name}: {error}"))),
        Ok(Ok(output)) => Ok(output),
    }
}
