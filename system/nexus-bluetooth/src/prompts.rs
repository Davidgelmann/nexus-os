//! Questions to the person during pairing.
//!
//! At most one prompt is open for each device. Every prompt ends exactly once:
//! by an answer, by BlueZ, by a newer prompt or by the time limit. Nothing is
//! ever accepted without an answer.

use std::collections::HashMap;
use std::sync::{Arc, Mutex, MutexGuard, PoisonError};
use std::time::Duration;

use nexus_core::{Error, Result};
use tokio::sync::{mpsc, oneshot};
use tokio::time::Instant;

use crate::address::{Address, Peer};
use crate::model::Device;

/// A yes this soon after a prompt took the place of another one was meant for
/// the old one: nobody reads and answers that fast.
const TOO_SOON: Duration = Duration::from_millis(500);

/// What the person has to do. The names are part of the contract.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Kind {
    Confirm,
    Show,
    EnterPin,
    EnterPasskey,
    Authorize,
}

impl Kind {
    pub fn as_str(self) -> &'static str {
        match self {
            Self::Confirm => "confirm",
            Self::Show => "show",
            Self::EnterPin => "enter-pin",
            Self::EnterPasskey => "enter-passkey",
            Self::Authorize => "authorize",
        }
    }

    fn check(self, code: &str) -> Result<()> {
        let valid = match self {
            // The limits of BlueZ: 1 to 16 characters.
            Self::EnterPin => {
                (1..=16).contains(&code.len()) && code.bytes().all(|byte| byte.is_ascii_graphic())
            }
            Self::EnterPasskey => {
                (1..=6).contains(&code.len()) && code.bytes().all(|byte| byte.is_ascii_digit())
            }
            _ => true,
        };
        if valid {
            Ok(())
        } else {
            Err(Error::InvalidArgument(match self {
                Self::EnterPin => "a PIN has 1 to 16 letters or digits".into(),
                _ => "a passkey has 1 to 6 digits".into(),
            }))
        }
    }
}

/// What the clients have to hear, in this order.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Event {
    Requested {
        address: Address,
        kind: Kind,
        code: String,
    },
    Ended(Address),
}

/// How a question ended.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Answer {
    /// Holds the code that the person entered, if the question asks for one.
    Accepted(String),
    Refused,
    /// Nobody answered in time, or BlueZ took the question back.
    Cancelled,
}

/// What a client's answer to a prompt that only shows a code means.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Effect {
    /// The prompt has its answer.
    Answered,
    /// The person gave up while a code was shown: the pairing has to stop.
    Stop,
    /// There is nothing to do.
    Nothing,
}

#[derive(Debug)]
struct Prompt {
    id: u64,
    /// The address that clients heard. The device can get another one later.
    address: Address,
    /// A yes before this time is refused.
    ready: Option<Instant>,
    kind: Kind,
    code: String,
    /// `None` for [`Kind::Show`], which needs no answer.
    reply: Option<oneshot::Sender<Answer>>,
    /// The device when the prompt opened or later. See [`Prompts::observe`].
    paired: bool,
    connected: bool,
}

#[derive(Debug, Default)]
struct Open {
    next: u64,
    /// By the path of the device.
    prompts: HashMap<String, Prompt>,
    /// When prompts ended without an answer, for as long as that matters.
    ended: HashMap<String, Instant>,
    /// The serial number of the last `Cancel` from BlueZ. zbus runs each call
    /// in its own task, so a question can get here after its cancellation.
    cancelled: u32,
}

#[derive(Clone, Debug)]
pub struct Prompts {
    open: Arc<Mutex<Open>>,
    events: mpsc::UnboundedSender<Event>,
    limit: Duration,
}

impl Prompts {
    pub fn new(limit: Duration) -> (Self, mpsc::UnboundedReceiver<Event>) {
        let (events, receiver) = mpsc::unbounded_channel();
        let open = Arc::default();
        (
            Self {
                open,
                events,
                limit,
            },
            receiver,
        )
    }

    fn open(&self) -> MutexGuard<'_, Open> {
        self.open.lock().unwrap_or_else(PoisonError::into_inner)
    }

    fn send(&self, event: Event) {
        // The receiver only closes when the service stops.
        let _ = self.events.send(event);
    }

    fn insert(&self, open: &mut Open, path: &str, mut prompt: Prompt) {
        // A direct successor, or one after BlueZ took the old one back.
        self.take(open, path);
        let now = Instant::now();
        open.ended.retain(|_, ended| now < *ended + TOO_SOON);
        if open.ended.contains_key(path) {
            prompt.ready = Some(now + TOO_SOON);
        }
        self.send(Event::Requested {
            address: prompt.address.clone(),
            kind: prompt.kind,
            code: prompt.code.clone(),
        });
        open.prompts.insert(path.to_owned(), prompt);
    }

    /// Ends a prompt without an answer.
    fn take(&self, open: &mut Open, path: &str) -> Option<Prompt> {
        let prompt = self.close(open, path)?;
        open.ended.insert(path.to_owned(), Instant::now());
        Some(prompt)
    }

    fn close(&self, open: &mut Open, path: &str) -> Option<Prompt> {
        let prompt = open.prompts.remove(path)?;
        self.send(Event::Ended(prompt.address.clone()));
        Some(prompt)
    }

    /// The device whose open prompt has this address.
    pub fn find(&self, address: &Address) -> Option<String> {
        self.open()
            .prompts
            .iter()
            .find(|(_, prompt)| prompt.address == *address)
            .map(|(path, _)| path.clone())
    }

    /// Asks the person. `serial` is the number of BlueZ's message.
    pub async fn ask(&self, peer: &Peer, kind: Kind, code: String, serial: u32) -> Answer {
        let (reply, answer) = oneshot::channel();
        let id = {
            let mut open = self.open();
            if serial < open.cancelled {
                return Answer::Cancelled;
            }
            open.next += 1;
            let id = open.next;
            let prompt = Prompt {
                id,
                address: peer.address.clone(),
                ready: None,
                kind,
                code,
                reply: Some(reply),
                paired: false,
                connected: false,
            };
            self.insert(&mut open, &peer.path, prompt);
            id
        };
        match tokio::time::timeout(self.limit, answer).await {
            Ok(answer) => answer.unwrap_or(Answer::Cancelled),
            Err(_) => {
                tracing::info!(address = %peer.address, "nobody answered the pairing request");
                self.expire(&peer.path, id);
                Answer::Cancelled
            }
        }
    }

    /// Shows a code. BlueZ repeats the call for each key typed on the device,
    /// which clients do not have to know.
    pub fn show(&self, peer: &Peer, code: String, device: Option<&Device>) {
        let mut open = self.open();
        if let Some(prompt) = open.prompts.get(&peer.path)
            && prompt.kind == Kind::Show
            && prompt.code == code
        {
            return;
        }
        open.next += 1;
        let id = open.next;
        let prompt = Prompt {
            id,
            address: peer.address.clone(),
            ready: None,
            kind: Kind::Show,
            code,
            reply: None,
            paired: device.is_some_and(|device| device.paired),
            connected: device.is_some_and(|device| device.connected),
        };
        self.insert(&mut open, &peer.path, prompt);
        let (prompts, path) = (self.clone(), peer.path.clone());
        tokio::spawn(async move {
            tokio::time::sleep(prompts.limit).await;
            prompts.expire(&path, id);
        });
    }

    fn expire(&self, path: &str, id: u64) {
        let mut open = self.open();
        if open.prompts.get(path).is_some_and(|prompt| prompt.id == id) {
            self.take(&mut open, path);
        }
    }

    /// Takes the answer of a client. A wrong code leaves the prompt open, and so
    /// does a yes that comes too soon. A no is safe at any time.
    pub fn answer(&self, path: &str, accept: bool, code: &str) -> Result<Effect> {
        let mut open = self.open();
        let prompt = open
            .prompts
            .get(path)
            .ok_or_else(|| Error::NotFound("the device has no open pairing request".into()))?;
        if prompt.reply.is_none() {
            return Ok(if accept {
                Effect::Nothing
            } else {
                Effect::Stop
            });
        }
        if accept {
            if prompt.ready.is_some_and(|ready| Instant::now() < ready) {
                return Err(Error::Busy(
                    "the pairing request has just changed, so look at it again".into(),
                ));
            }
            prompt.kind.check(code)?;
        }
        let answer = if accept {
            Answer::Accepted(code.to_owned())
        } else {
            Answer::Refused
        };
        if let Some(reply) = self.close(&mut open, path).and_then(|prompt| prompt.reply) {
            // BlueZ may have stopped waiting in the meantime.
            let _ = reply.send(answer);
        }
        Ok(Effect::Answered)
    }

    /// Closes the prompt of a device, if there is one. A question ends as
    /// cancelled. Tells whether one was open.
    pub fn end(&self, path: &str) -> bool {
        let mut open = self.open();
        self.take(&mut open, path).is_some()
    }

    /// BlueZ takes back its question. It has only one at a time and does not
    /// name the device. Without a question, the call is about shown codes.
    pub fn cancel(&self, serial: u32) {
        let mut open = self.open();
        open.cancelled = serial;
        let asks = open.prompts.values().any(|prompt| prompt.reply.is_some());
        self.take_all(&mut open, |prompt| prompt.reply.is_some() == asks);
    }

    /// BlueZ is gone, or it dropped the agent.
    pub fn end_all(&self) {
        let mut open = self.open();
        // A new daemon counts its messages from the start.
        open.cancelled = 0;
        self.take_all(&mut open, |_| true);
    }

    fn take_all(&self, open: &mut Open, filter: impl Fn(&Prompt) -> bool) {
        let paths: Vec<_> = open
            .prompts
            .iter()
            .filter(|(_, prompt)| filter(prompt))
            .map(|(path, _)| path.clone())
            .collect();
        for path in paths {
            self.take(open, &path);
        }
    }

    /// Closes a shown code once the device is paired, gone or disconnected.
    /// BlueZ 5.85 does not call `Cancel` for shown codes.
    pub fn observe(&self, path: &str, device: Option<&Device>) {
        let mut open = self.open();
        let Some(prompt) = open.prompts.get_mut(path) else {
            return;
        };
        if prompt.kind != Kind::Show {
            return;
        }
        let over = match device {
            None => true,
            Some(device) => {
                let over =
                    (device.paired && !prompt.paired) || (prompt.connected && !device.connected);
                prompt.paired = device.paired;
                prompt.connected = device.connected;
                over
            }
        };
        if over {
            self.take(&mut open, path);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const LIMIT: Duration = Duration::from_secs(55);

    fn address(last: u8) -> Address {
        Address::parse(&format!("AA:BB:CC:DD:EE:{last:02X}")).unwrap()
    }

    fn path(last: u8) -> String {
        format!("/org/bluez/hci0/dev_AA_BB_CC_DD_EE_{last:02X}")
    }

    fn peer(last: u8) -> Peer {
        Peer {
            path: path(last),
            address: address(last),
        }
    }

    fn requested(address: &Address, kind: Kind, code: &str) -> Event {
        Event::Requested {
            address: address.clone(),
            kind,
            code: code.into(),
        }
    }

    fn ask(prompts: &Prompts, kind: Kind, serial: u32) -> tokio::task::JoinHandle<Answer> {
        let prompts = prompts.clone();
        tokio::spawn(async move { prompts.ask(&peer(1), kind, String::new(), serial).await })
    }

    #[tokio::test]
    async fn an_answer_ends_the_prompt_once() {
        let (prompts, mut events) = Prompts::new(LIMIT);
        let answer = ask(&prompts, Kind::EnterPasskey, 1);
        let device = address(1);
        assert_eq!(
            events.recv().await.unwrap(),
            requested(&device, Kind::EnterPasskey, "")
        );
        for code in ["", "1234567", "12a", "-1", "+12"] {
            let result = prompts.answer(&path(1), true, code);
            assert!(matches!(result, Err(Error::InvalidArgument(_))), "{code}");
        }
        assert_eq!(
            prompts.answer(&path(1), true, "000042"),
            Ok(Effect::Answered)
        );
        assert_eq!(answer.await.unwrap(), Answer::Accepted("000042".into()));
        assert_eq!(events.recv().await.unwrap(), Event::Ended(device.clone()));
        assert!(matches!(
            prompts.answer(&path(1), true, "000042"),
            Err(Error::NotFound(_))
        ));
        assert!(events.try_recv().is_err());
    }

    #[test]
    fn pins_have_limits() {
        assert!(Kind::EnterPin.check("0000").is_ok());
        assert!(Kind::EnterPin.check("1234567890abcdef").is_ok());
        for code in ["", "1234567890abcdefg", "12 34", "ä"] {
            assert!(Kind::EnterPin.check(code).is_err(), "{code}");
        }
        // Other prompts ignore the code.
        assert!(Kind::Confirm.check("anything").is_ok());
    }

    #[tokio::test(start_paused = true)]
    async fn silence_is_never_a_yes() {
        let (prompts, mut events) = Prompts::new(LIMIT);
        let answer = prompts
            .ask(&peer(1), Kind::Authorize, String::new(), 1)
            .await;
        assert_eq!(answer, Answer::Cancelled);
        assert!(matches!(
            events.recv().await.unwrap(),
            Event::Requested { .. }
        ));
        assert_eq!(events.recv().await.unwrap(), Event::Ended(address(1)));
    }

    #[tokio::test]
    async fn a_cancelled_question_does_not_open_later() {
        let (prompts, mut events) = Prompts::new(LIMIT);
        prompts.cancel(8);
        let answer = prompts
            .ask(&peer(1), Kind::Confirm, "123456".into(), 7)
            .await;
        assert_eq!(answer, Answer::Cancelled);
        assert!(events.try_recv().is_err());
        // The next question is a new one.
        let answer = ask(&prompts, Kind::Confirm, 9);
        events.recv().await.unwrap();
        prompts.cancel(10);
        assert_eq!(answer.await.unwrap(), Answer::Cancelled);
        assert_eq!(events.recv().await.unwrap(), Event::Ended(address(1)));
    }

    #[tokio::test]
    async fn a_new_prompt_replaces_the_old() {
        let (prompts, mut events) = Prompts::new(LIMIT);
        let answer = ask(&prompts, Kind::Confirm, 1);
        events.recv().await.unwrap();
        prompts.show(&peer(1), "123456".into(), None);
        assert_eq!(answer.await.unwrap(), Answer::Cancelled);
        assert_eq!(events.recv().await.unwrap(), Event::Ended(address(1)));
        assert_eq!(
            events.recv().await.unwrap(),
            requested(&address(1), Kind::Show, "123456")
        );
    }

    #[tokio::test(start_paused = true)]
    async fn a_yes_for_the_old_prompt_does_not_count() {
        let (prompts, mut events) = Prompts::new(LIMIT);
        let step = Duration::from_millis(1);
        let too_soon =
            |prompts: &Prompts| matches!(prompts.answer(&path(1), true, ""), Err(Error::Busy(_)));
        let _old = ask(&prompts, Kind::Confirm, 1);
        events.recv().await.unwrap();
        // One replaces the other directly.
        let answer = ask(&prompts, Kind::Authorize, 2);
        events.recv().await.unwrap();
        events.recv().await.unwrap();
        assert!(too_soon(&prompts));
        tokio::time::advance(TOO_SOON - step).await;
        assert!(too_soon(&prompts));
        tokio::time::advance(step).await;
        assert_eq!(prompts.answer(&path(1), true, ""), Ok(Effect::Answered));
        assert_eq!(answer.await.unwrap(), Answer::Accepted(String::new()));
        events.recv().await.unwrap();

        // An answered prompt leaves no doubt about the next one. Then BlueZ
        // takes that back and asks again.
        let _old = ask(&prompts, Kind::Confirm, 3);
        events.recv().await.unwrap();
        assert!(prompts.open().prompts[&path(1)].ready.is_none());
        prompts.cancel(4);
        events.recv().await.unwrap();
        tokio::time::advance(TOO_SOON - step).await;
        let answer = ask(&prompts, Kind::Confirm, 5);
        events.recv().await.unwrap();
        assert!(too_soon(&prompts));
        // No is always possible.
        assert_eq!(prompts.answer(&path(1), false, ""), Ok(Effect::Answered));
        assert_eq!(answer.await.unwrap(), Answer::Refused);
    }

    #[tokio::test]
    async fn the_address_of_a_prompt_stays() {
        let (prompts, mut events) = Prompts::new(LIMIT);
        prompts.show(&peer(1), "123456".into(), None);
        events.recv().await.unwrap();
        assert_eq!(prompts.find(&address(1)), Some(path(1)));
        // The device has its real address now, and the code is shown again.
        let real = Peer {
            path: path(1),
            address: address(9),
        };
        prompts.show(&real, "123456".into(), None);
        assert!(prompts.end(&path(1)));
        assert_eq!(events.recv().await.unwrap(), Event::Ended(address(1)));
        assert_eq!(prompts.find(&address(1)), None);
    }

    #[tokio::test]
    async fn shows_a_code_until_the_device_is_paired() {
        let (prompts, mut events) = Prompts::new(LIMIT);
        let device = address(1);
        let mut state = Device::default();
        prompts.show(&peer(1), "123456".into(), Some(&state));
        events.recv().await.unwrap();
        // Typing on the device repeats the call.
        prompts.show(&peer(1), "123456".into(), Some(&state));
        assert_eq!(prompts.answer(&path(1), true, ""), Ok(Effect::Nothing));
        assert_eq!(prompts.answer(&path(1), false, ""), Ok(Effect::Stop));
        state.connected = true;
        prompts.observe(&path(1), Some(&state));
        assert!(events.try_recv().is_err());
        state.paired = true;
        prompts.observe(&path(1), Some(&state));
        assert_eq!(events.try_recv().unwrap(), Event::Ended(device.clone()));

        prompts.show(&peer(1), "654321".into(), Some(&state));
        events.recv().await.unwrap();
        prompts.observe(&path(1), Some(&state));
        assert!(events.try_recv().is_err());
        state.connected = false;
        prompts.observe(&path(1), Some(&state));
        assert_eq!(events.try_recv().unwrap(), Event::Ended(device));
    }

    #[tokio::test]
    async fn cancel_is_about_the_question_first() {
        let (prompts, mut events) = Prompts::new(LIMIT);
        prompts.show(&peer(2), "123456".into(), None);
        events.recv().await.unwrap();
        let answer = ask(&prompts, Kind::Confirm, 5);
        events.recv().await.unwrap();
        prompts.cancel(6);
        assert_eq!(answer.await.unwrap(), Answer::Cancelled);
        assert_eq!(events.recv().await.unwrap(), Event::Ended(address(1)));
        prompts.cancel(7);
        assert_eq!(events.recv().await.unwrap(), Event::Ended(address(2)));
    }
}
