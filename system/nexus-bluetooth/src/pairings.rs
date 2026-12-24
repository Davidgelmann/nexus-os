//! The pairings that clients started.

use std::collections::HashMap;
use std::sync::{Arc, Mutex, MutexGuard, PoisonError};

use nexus_core::{Error, Result};
use tokio::sync::watch;

use crate::address::Peer;
use crate::prompts::Prompts;

#[derive(Debug)]
struct Entry {
    declined: bool,
    /// `None` while the pairing runs.
    outcome: watch::Receiver<Option<bool>>,
}

#[derive(Clone, Debug, Default)]
pub struct Pairings {
    /// By the path of the device.
    running: Arc<Mutex<HashMap<String, Entry>>>,
}

/// One pairing. It runs until `finish`, or until it is dropped, which means that
/// it failed. Both close the prompt of the device.
#[derive(Debug)]
pub struct Pairing {
    path: String,
    pairings: Pairings,
    prompts: Prompts,
    outcome: watch::Sender<Option<bool>>,
}

impl Pairings {
    fn running(&self) -> MutexGuard<'_, HashMap<String, Entry>> {
        self.running.lock().unwrap_or_else(PoisonError::into_inner)
    }

    pub fn start(&self, peer: &Peer, prompts: &Prompts) -> Result<Pairing> {
        let mut running = self.running();
        if running.contains_key(&peer.path) {
            let address = &peer.address;
            return Err(Error::Busy(format!("{address} is already being paired")));
        }
        let (outcome, receiver) = watch::channel(None);
        running.insert(
            peer.path.clone(),
            Entry {
                declined: false,
                outcome: receiver,
            },
        );
        Ok(Pairing {
            path: peer.path.clone(),
            pairings: self.clone(),
            prompts: prompts.clone(),
            outcome,
        })
    }

    /// Whether BlueZ is still pairing this device.
    pub fn is_running(&self, path: &str) -> bool {
        self.running()
            .get(path)
            .is_some_and(|entry| entry.outcome.borrow().is_none())
    }

    /// Notes that the person said no, so that the result says so too.
    pub fn decline(&self, path: &str) {
        if let Some(entry) = self.running().get_mut(path) {
            entry.declined = true;
        }
    }

    /// Waits for the end of a pairing. `None` if there is none.
    pub async fn outcome(&self, path: &str) -> Option<bool> {
        let mut outcome = self.running().get(path)?.outcome.clone();
        // The sender only goes away without a value when the pairing failed.
        let result = outcome.wait_for(Option::is_some).await;
        Some(result.is_ok_and(|outcome| *outcome == Some(true)))
    }
}

impl Pairing {
    pub fn declined(&self) -> bool {
        self.pairings
            .running()
            .get(&self.path)
            .is_some_and(|entry| entry.declined)
    }

    /// BlueZ is done. The device keeps its entry until this is dropped, because
    /// it only gets trusted now.
    pub fn finish(&self, success: bool) {
        self.outcome.send_replace(Some(success));
        self.prompts.end(&self.path);
    }
}

impl Drop for Pairing {
    fn drop(&mut self) {
        self.pairings.running().remove(&self.path);
        if self.outcome.borrow().is_none() {
            self.prompts.end(&self.path);
        }
    }
}

#[cfg(test)]
mod tests {
    use std::time::Duration;

    use super::*;
    use crate::address::Address;

    #[tokio::test]
    async fn one_pairing_for_each_device() {
        let (prompts, mut events) = Prompts::new(Duration::from_secs(55));
        let pairings = Pairings::default();
        let path = "/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF";
        let peer = Peer {
            path: path.to_owned(),
            address: Address::parse("AA:BB:CC:DD:EE:FF").unwrap(),
        };
        assert_eq!(pairings.outcome(path).await, None);

        let pairing = pairings.start(&peer, &prompts).unwrap();
        assert!(pairings.is_running(path));
        assert!(matches!(
            pairings.start(&peer, &prompts),
            Err(Error::Busy(_))
        ));
        assert!(!pairing.declined());
        pairings.decline(path);
        assert!(pairing.declined());
        prompts.show(&peer, "123456".into(), None);
        let (outcome, ()) = tokio::join!(pairings.outcome(path), async {
            pairing.finish(true);
        });
        assert_eq!(outcome, Some(true));
        // It is over for BlueZ, but the device is not trusted yet.
        assert!(!pairings.is_running(path));
        assert_eq!(pairings.outcome(path).await, Some(true));
        assert!(pairings.start(&peer, &prompts).is_err());
        drop(pairing);
        assert_eq!(pairings.outcome(path).await, None);
        events.recv().await.unwrap();
        assert_eq!(
            events.recv().await.unwrap(),
            crate::prompts::Event::Ended(peer.address.clone())
        );

        // One that just stops counts as failed.
        let pairing = pairings.start(&peer, &prompts).unwrap();
        let (outcome, ()) = tokio::join!(pairings.outcome(path), async { drop(pairing) });
        assert_eq!(outcome, Some(false));
    }
}
