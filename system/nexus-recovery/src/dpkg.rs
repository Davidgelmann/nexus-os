//! Whether packages change at this moment. A system in the middle of that is not
//! worth a snapshot, and one that gets replaced then loses half of the change.

use std::fs::File;
use std::io::ErrorKind;

use nexus_core::{Error, Result};
use rustix::process::{Flock, FlockType, fcntl_getlk};

use crate::host::Host;

/// APT holds the first one during a whole run, dpkg both while it works.
const LOCKS: [&str; 2] = ["var/lib/dpkg/lock-frontend", "var/lib/dpkg/lock"];

/// Fails with `Busy` while a program holds one of the locks. This only asks, so
/// it never gets in the way of a package manager.
pub fn check_idle(host: &Host) -> Result<()> {
    for path in LOCKS {
        let file = match File::open(host.inside(path)) {
            Ok(file) => file,
            Err(error) if error.kind() == ErrorKind::NotFound => continue,
            Err(error) => return Err(error.into()),
        };
        let holder =
            fcntl_getlk(&file, &Flock::from(FlockType::WriteLock)).map_err(std::io::Error::from)?;
        if holder.is_some() {
            return Err(Error::Busy(
                "packages are being changed, try again when that is done".into(),
            ));
        }
    }
    Ok(())
}
