//! Learns from the kernel that a backlight changed, appeared or went away.
//!
//! inotify does not see changes that the kernel makes in sysfs. The kernel does
//! send a `change` event for each write to a backlight, by any program, and for
//! each brightness key that a driver handles. These events come from a netlink
//! socket that needs no rights and no udev.

use std::io;
use std::os::fd::OwnedFd;
use std::sync::Arc;
use std::thread;

use rustix::io::Errno;
use rustix::net::netlink::{KOBJECT_UEVENT, SocketAddrNetlink};
use rustix::net::{AddressFamily, RecvFlags, SocketFlags, SocketType, bind, recv, socket_with};
use tokio::sync::Notify;

/// The multicast group of the kernel. Group 2 has the events of udev.
const KERNEL_GROUP: u32 = 1;
/// The kernel limits an event to 2 KiB plus its path.
const EVENT_SIZE: usize = 8192;

/// Wakes `changed` for every event about a backlight.
///
/// This uses a thread that sleeps in the kernel until the program ends. Tokio
/// can only wait for such a socket through a function that is unsafe.
pub fn watch(changed: Arc<Notify>) -> io::Result<()> {
    let socket = open()?;
    thread::Builder::new()
        .name("backlight-events".into())
        .spawn(move || {
            let error = forward(&socket, &changed);
            tracing::warn!(%error, "no longer watching the brightness");
        })?;
    Ok(())
}

fn open() -> io::Result<OwnedFd> {
    let socket = socket_with(
        AddressFamily::NETLINK,
        SocketType::DGRAM,
        SocketFlags::CLOEXEC,
        Some(KOBJECT_UEVENT),
    )?;
    bind(&socket, &SocketAddrNetlink::new(0, KERNEL_GROUP))?;
    Ok(socket)
}

/// Returns only when the socket fails.
fn forward(socket: &OwnedFd, changed: &Notify) -> Errno {
    let mut buffer = [0; EVENT_SIZE];
    loop {
        match recv(socket, &mut buffer, RecvFlags::empty()) {
            Ok((length, _)) if is_backlight(&buffer[..length.min(EVENT_SIZE)]) => {
                changed.notify_one();
            }
            Ok(_) | Err(Errno::INTR) => {}
            // The queue was full and events are lost, maybe ours.
            Err(Errno::NOBUFS) => changed.notify_one(),
            Err(error) => return error,
        }
    }
}

/// An event is `ACTION@PATH` and then `KEY=VALUE` texts, each ending with a
/// zero byte.
fn is_backlight(event: &[u8]) -> bool {
    event
        .split(|byte| *byte == 0)
        .any(|field| field == b"SUBSYSTEM=backlight")
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn picks_backlight_events() {
        let event = b"change@/devices/pci0/intel_backlight\0ACTION=change\0\
            SUBSYSTEM=backlight\0SOURCE=hotkey\0SEQNUM=9\0";
        assert!(is_backlight(event));
        assert!(!is_backlight(b"add@/x\0SUBSYSTEM=backlight-like\0"));
        assert!(!is_backlight(b"add@/SUBSYSTEM=backlight\0SUBSYSTEM=net\0"));
        assert!(!is_backlight(b""));
    }

    #[test]
    fn the_kernel_accepts_the_socket() {
        open().unwrap();
    }

    /// Needs an event from outside, so it only runs by hand: start it and then,
    /// as root, write `change` to `/sys/class/mem/null/uevent`.
    #[test]
    #[ignore = "needs a write to sysfs"]
    fn receives_kernel_events() {
        let socket = open().unwrap();
        let mut buffer = [0; EVENT_SIZE];
        loop {
            let (length, _) = recv(&socket, &mut buffer, RecvFlags::empty()).unwrap();
            if buffer[..length].starts_with(b"change@/devices/virtual/mem/null\0") {
                return;
            }
        }
    }
}
