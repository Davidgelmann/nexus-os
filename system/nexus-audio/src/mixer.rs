//! The state of the sound server, and changes to it.
//!
//! A slider sends volumes faster than the server applies them. So each control
//! has one [`Slot`] with the newest wish and at most one request on its way.
//! Older wishes are dropped. Until the server has caught up, its answers are
//! older than the wish, so the wish wins over them.

use std::collections::HashMap;
use std::sync::{Arc, Mutex, MutexGuard, PoisonError};
use std::time::Duration;

use nexus_core::{Error, Result};
use tokio::sync::Notify;

use crate::model::{Kind, Snapshot, Target, View};
use crate::pulse::{Change, Pulse};

/// The server reports one change with several events.
const COALESCE: Duration = Duration::from_millis(15);
const RETRY_FIRST: Duration = Duration::from_millis(250);
const RETRY_LAST: Duration = Duration::from_secs(5);

/// Where a request comes from. The bus runs requests at the same time, so the
/// serial number tells which of two from the same client is newer.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Caller {
    pub name: String,
    pub serial: u32,
}

impl Caller {
    fn is_older_than(&self, other: &Self) -> bool {
        // Serial numbers wrap around.
        self.name == other.name && self.serial.wrapping_sub(other.serial) > u32::MAX / 2
    }
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Setting {
    Volume(f64),
    Muted(bool),
}

#[derive(Clone, Copy, Debug, Eq, Hash, PartialEq)]
struct Control {
    target: Target,
    is_volume: bool,
}

#[derive(Debug)]
struct Slot {
    wish: Setting,
    caller: Caller,
    /// Counts the wishes.
    version: u64,
    /// The wish still has to be sent.
    unsent: bool,
    /// A task is sending wishes.
    busy: bool,
}

#[derive(Debug, Default)]
struct State {
    pulse: Option<Pulse>,
    /// Counts the connections. IDs mean something else after a restart.
    epoch: u64,
    snapshot: Snapshot,
    slots: HashMap<Control, Slot>,
}

impl State {
    fn connected(&self) -> Result<&Pulse> {
        self.pulse
            .as_ref()
            .ok_or_else(|| Error::NotAvailable("the sound server is not running".into()))
    }

    fn apply(&mut self, target: Target, setting: Setting) {
        apply(&mut self.snapshot, target, setting);
    }

    /// The controls where the server is up to date.
    fn settled(&self) -> HashMap<Control, u64> {
        self.slots
            .iter()
            .filter(|(_, slot)| !slot.busy)
            .map(|(control, slot)| (*control, slot.version))
            .collect()
    }

    /// Takes over an answer. `settled` is from before the question.
    fn update(&mut self, mut snapshot: Snapshot, settled: &HashMap<Control, u64>) {
        snapshot.inherit(&self.snapshot);
        self.snapshot = snapshot;
        let snapshot = &mut self.snapshot;
        self.slots.retain(|control, slot| {
            if slot.busy || settled.get(control) != Some(&slot.version) {
                apply(snapshot, control.target, slot.wish);
            }
            slot.busy || snapshot.controls(control.target).is_some()
        });
    }
}

fn apply(snapshot: &mut Snapshot, target: Target, setting: Setting) {
    let Some((levels, muted)) = snapshot.controls_mut(target) else {
        return;
    };
    match setting {
        Setting::Volume(volume) => levels.set(volume),
        Setting::Muted(value) => *muted = value,
    }
}

#[derive(Debug, Default)]
struct Shared {
    state: Mutex<State>,
    /// The server or a finished request changed something: ask again.
    stale: Arc<Notify>,
    /// [`Mixer::view`] has another value.
    changed: Notify,
}

/// The sound server as the interface sees it.
#[derive(Clone, Debug)]
pub struct Mixer {
    shared: Arc<Shared>,
}

impl Mixer {
    /// Starts to follow the sound server, now or once it runs.
    pub fn start(server: Option<String>) -> Self {
        let mixer = Self {
            shared: Arc::default(),
        };
        tokio::spawn(follow(mixer.clone(), server));
        mixer
    }

    fn state(&self) -> MutexGuard<'_, State> {
        self.shared
            .state
            .lock()
            .unwrap_or_else(PoisonError::into_inner)
    }

    pub fn view(&self) -> View {
        let state = self.state();
        View::new(state.pulse.is_some(), &state.snapshot)
    }

    /// Waits for a change of [`Mixer::view`] and for the rest of its burst.
    pub async fn changed(&self) {
        self.shared.changed.notified().await;
        tokio::time::sleep(COALESCE).await;
    }

    pub fn default_target(&self, kind: Kind) -> Result<Target> {
        let state = self.state();
        state.connected()?;
        state
            .snapshot
            .default_device(kind)
            .map(|device| device.target)
            .ok_or_else(|| {
                let name = if kind == Kind::Output {
                    "output"
                } else {
                    "input"
                };
                Error::NotAvailable(format!("there is no {name}"))
            })
    }

    /// Sets a volume or mute. It counts at once and goes to the server soon.
    /// If the server refuses it, the next snapshot takes it back.
    pub fn set(&self, target: Target, setting: Setting, caller: Caller) -> Result<()> {
        let mut guard = self.state();
        let state = &mut *guard;
        state.connected()?;
        let (levels, _) = state.snapshot.controls(target).ok_or_else(|| {
            Error::NotFound(format!("no {:?} with the ID {}", target.kind, target.id))
        })?;
        let is_volume = matches!(setting, Setting::Volume(_));
        if is_volume && levels.raw().is_empty() {
            return Err(Error::Failed("this has no volume control".into()));
        }
        let control = Control { target, is_volume };
        let slot = state.slots.entry(control).or_insert_with(|| Slot {
            wish: setting,
            caller: caller.clone(),
            version: 0,
            unsent: false,
            busy: false,
        });
        if caller.is_older_than(&slot.caller) {
            return Ok(());
        }
        slot.wish = setting;
        slot.caller = caller;
        slot.version += 1;
        slot.unsent = true;
        if !std::mem::replace(&mut slot.busy, true) {
            tokio::spawn(send_wishes(self.clone(), control, state.epoch));
        }
        state.apply(target, setting);
        self.shared.changed.notify_one();
        Ok(())
    }

    pub async fn set_default(&self, kind: Kind, name: &str) -> Result<()> {
        let pulse = {
            let state = self.state();
            let pulse = state.connected()?.clone();
            find_device(&state.snapshot, kind, name)?;
            pulse
        };
        let name = name.to_owned();
        self.change(pulse, Change::Default { kind, name }).await
    }

    pub async fn move_stream(&self, stream: Target, device: &str) -> Result<()> {
        let kind = match stream.kind {
            Kind::Capture | Kind::Input => Kind::Input,
            Kind::Playback | Kind::Output => Kind::Output,
        };
        let (pulse, device) = {
            let state = self.state();
            let pulse = state.connected()?.clone();
            if state.snapshot.controls(stream).is_none() {
                return Err(Error::NotFound(format!("no stream {}", stream.id)));
            }
            (pulse, find_device(&state.snapshot, kind, device)?.id)
        };
        self.change(pulse, Change::Move { stream, device }).await
    }

    async fn change(&self, pulse: Pulse, change: Change) -> Result<()> {
        let result = pulse.change(change).await;
        self.shared.stale.notify_one();
        result
    }

    fn connected(&self, pulse: Pulse, snapshot: Snapshot) {
        let mut state = self.state();
        state.epoch += 1;
        state.pulse = Some(pulse);
        state.snapshot = snapshot;
        self.shared.changed.notify_one();
    }

    fn disconnected(&self) {
        let mut state = self.state();
        state.pulse = None;
        state.snapshot = Snapshot::default();
        state.slots.clear();
        self.shared.changed.notify_one();
    }
}

fn find_device(snapshot: &Snapshot, kind: Kind, name: &str) -> Result<Target> {
    snapshot
        .device_named(kind, name)
        .map(|device| device.target)
        .ok_or_else(|| Error::NotFound(format!("no {kind:?} with the name {name:?}")))
}

/// Sends the newest wish until there is no newer one.
async fn send_wishes(mixer: Mixer, control: Control, epoch: u64) {
    loop {
        let (pulse, change) = {
            let mut guard = mixer.state();
            let state = &mut *guard;
            let (Some(pulse), true) = (&state.pulse, state.epoch == epoch) else {
                return;
            };
            let Some(slot) = state.slots.get_mut(&control) else {
                return;
            };
            if !std::mem::take(&mut slot.unsent) {
                slot.busy = false;
                // From now on the server is right, also about a failure.
                mixer.shared.stale.notify_one();
                return;
            }
            let target = control.target;
            let change = match slot.wish {
                Setting::Muted(muted) => Change::Muted { target, muted },
                Setting::Volume(_) => {
                    // The snapshot already has the wish for each channel. If
                    // the device is gone, the empty list fails.
                    let controls = state.snapshot.controls(target);
                    let levels = controls.map(|(levels, _)| levels.raw().to_vec());
                    Change::Volume {
                        target,
                        levels: levels.unwrap_or_default(),
                    }
                }
            };
            (pulse.clone(), change)
        };
        if let Err(error) = pulse.change(change).await {
            tracing::warn!(?control, %error, "the sound server refused a change");
            // Also finds out whether the server still answers at all.
            mixer.shared.stale.notify_one();
        }
    }
}

/// Connects again and again, with longer and longer pauses.
async fn follow(mixer: Mixer, server: Option<String>) {
    let mut pause = RETRY_FIRST;
    loop {
        match follow_once(&mixer, server.clone()).await {
            Ok(()) => {
                tracing::info!("the sound server stopped");
                mixer.disconnected();
                pause = RETRY_FIRST;
            }
            Err(error) => tracing::debug!(%error, "no connection to the sound server"),
        }
        tokio::time::sleep(pause).await;
        pause = (pause * 2).min(RETRY_LAST);
    }
}

/// Follows one connection to its end. Fails if there was none.
async fn follow_once(mixer: &Mixer, server: Option<String>) -> Result<()> {
    let stale = &mixer.shared.stale;
    let pulse = Pulse::connect(server, stale.clone()).await?;
    mixer.connected(pulse.clone(), pulse.snapshot().await?);
    tracing::info!("connected to the sound server");
    loop {
        tokio::select! {
            () = pulse.closed() => return Ok(()),
            () = stale.notified() => {}
        }
        tokio::time::sleep(COALESCE).await;
        let settled = mixer.state().settled();
        match pulse.snapshot().await {
            Ok(snapshot) => {
                let mut state = mixer.state();
                state.update(snapshot, &settled);
                drop(state);
                mixer.shared.changed.notify_one();
            }
            Err(error) => {
                // It hangs or is gone. A new connection finds out which.
                tracing::warn!(%error, "the sound server gave no state");
                return Ok(());
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::model::Device;
    use crate::volume::Levels;

    const SPEAKER: Target = Target {
        kind: Kind::Output,
        id: 1,
    };
    const VOLUME: Control = Control {
        target: SPEAKER,
        is_volume: true,
    };

    fn caller(serial: u32) -> Caller {
        Caller {
            name: ":1.5".into(),
            serial,
        }
    }

    fn snapshot(level: u32) -> Snapshot {
        Snapshot {
            devices: vec![Device {
                target: SPEAKER,
                name: "speaker".into(),
                description: "Speaker".into(),
                levels: Levels::new(vec![level]),
                muted: false,
                shown: true,
            }],
            ..Snapshot::default()
        }
    }

    fn volume(state: &State) -> f64 {
        state.snapshot.controls(SPEAKER).unwrap().0.volume()
    }

    fn state(busy: bool) -> State {
        let slot = Slot {
            wish: Setting::Volume(0.5),
            caller: caller(1),
            version: 3,
            unsent: false,
            busy,
        };
        State {
            snapshot: snapshot(32768),
            slots: HashMap::from([(VOLUME, slot)]),
            ..State::default()
        }
    }

    #[test]
    fn orders_requests_of_one_client() {
        assert!(caller(4).is_older_than(&caller(5)));
        assert!(!caller(5).is_older_than(&caller(5)));
        assert!(!caller(6).is_older_than(&caller(5)));
        assert!(caller(u32::MAX).is_older_than(&caller(1)));
        assert!(!caller(1).is_older_than(&caller(u32::MAX)));
        assert!(!Caller::default().is_older_than(&caller(5)));
    }

    #[test]
    fn a_wish_wins_over_an_older_answer() {
        let mut busy = state(true);
        let settled = busy.settled();
        busy.update(snapshot(65536), &settled);
        assert_eq!(volume(&busy), 0.5);

        // The wish arrived and was applied while the server was answering.
        let mut later = state(false);
        later.update(snapshot(65536), &HashMap::from([(VOLUME, 2)]));
        assert_eq!(volume(&later), 0.5);
    }

    #[test]
    fn the_server_wins_once_it_is_up_to_date() {
        let mut state = state(false);
        let settled = state.settled();
        state.update(snapshot(65536), &settled);
        assert_eq!(volume(&state), 1.0);
        state.update(Snapshot::default(), &settled);
        assert!(state.slots.is_empty());
    }
}
