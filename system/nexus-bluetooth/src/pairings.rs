//! The pairings that clients started.

use std::collections::HashMap;
use std::sync::{Arc, Mutex, MutexGuard, PoisonError};

use nexus_core::{Error, Result};
use tokio::sync::watch;

use crate::address::Address;
use crate::prompts::Prompts;

#[derive(Debug)]
struct Entry {
    declined: bool,
    /// `None` while the pairing runs.
    outcome: watch::Receiver<Option<bool>>,
}

#[derive(Clone, Debug, Default)]
pub struct Pairings {
    running: Arc<Mutex<HashMap<Address, Entry>>>,
}

/// One running pairing. Dropping it closes the prompt of the device.
#[derive(Debug)]
pub struct Pairing {
    address: Address,
    pairings: Pairings,
    prompts: Prompts,
    outcome: watch::Sender<Option<bool>>,
}

impl Pairings {
    fn running(&self) -> MutexGuard<'_, HashMap<Address, Entry>> {
        self.running.lock().unwrap_or_else(PoisonError::into_inner)
    }

    pub fn start(&self, address: &Address, prompts: &Prompts) -> Result<Pairing> {
        let mut running = self.running();
        if running.contains_key(address) {
            return Err(Error::Busy(format!("{address} is already being paired")));
        }
        let (outcome, receiver) = watch::channel(None);
        running.insert(
            address.clone(),
            Entry {
                declined: false,
                outcome: receiver,
            },
        );
        Ok(Pairing {
            address: address.clone(),
            pairings: self.clone(),
            prompts: prompts.clone(),
            outcome,
        })
    }

    pub fn is_running(&self, address: &Address) -> bool {
        self.running().contains_key(address)
    }

    /// Notes that the person said no, so that the result says so too.
    pub fn decline(&self, address: &Address) {
        if let Some(entry) = self.running().get_mut(address) {
            entry.declined = true;
        }
    }

    /// Waits for the end of a running pairing. `None` if there is none.
    pub async fn outcome(&self, address: &Address) -> Option<bool> {
        let mut outcome = self.running().get(address)?.outcome.clone();
        // The sender only goes away without a value when the pairing failed.
        let result = outcome.wait_for(Option::is_some).await;
        Some(result.is_ok_and(|outcome| *outcome == Some(true)))
    }
}

impl Pairing {
    pub fn declined(&self) -> bool {
        self.pairings
            .running()
            .get(&self.address)
            .is_some_and(|entry| entry.declined)
    }

    pub fn finish(self, success: bool) {
        self.outcome.send_replace(Some(success));
    }
}

impl Drop for Pairing {
    fn drop(&mut self) {
        self.pairings.running().remove(&self.address);
        self.prompts.end(&self.address);
    }
}

#[cfg(test)]
mod tests {
    use std::time::Duration;

    use super::*;

    #[tokio::test]
    async fn one_pairing_for_each_device() {
        let (prompts, mut events) = Prompts::new(Duration::from_secs(55));
        let pairings = Pairings::default();
        let address = Address::parse("AA:BB:CC:DD:EE:FF").unwrap();
        assert_eq!(pairings.outcome(&address).await, None);

        let pairing = pairings.start(&address, &prompts).unwrap();
        assert!(matches!(
            pairings.start(&address, &prompts),
            Err(Error::Busy(_))
        ));
        assert!(!pairing.declined());
        pairings.decline(&address);
        assert!(pairing.declined());
        prompts.show(&address, "123456".into(), None);
        let (outcome, ()) = tokio::join!(pairings.outcome(&address), async {
            pairing.finish(true);
        });
        assert_eq!(outcome, Some(true));
        assert!(!pairings.is_running(&address));
        events.recv().await.unwrap();
        assert_eq!(
            events.recv().await.unwrap(),
            crate::prompts::Event::Ended(address.clone())
        );

        // One that just stops counts as failed.
        let pairing = pairings.start(&address, &prompts).unwrap();
        let (outcome, ()) = tokio::join!(pairings.outcome(&address), async { drop(pairing) });
        assert_eq!(outcome, Some(false));
    }
}
