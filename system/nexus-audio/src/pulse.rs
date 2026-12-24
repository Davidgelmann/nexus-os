//! One connection to the sound server through libpulse.
//!
//! libpulse objects belong to one thread, so each connection has its own. It
//! sleeps in poll until the server or a request wakes it, and it ends with the
//! connection or when [`Pulse`] is dropped.

use std::cell::RefCell;
use std::io::{Read, Write};
use std::os::fd::AsRawFd;
use std::os::unix::net::UnixStream;
use std::rc::Rc;
use std::sync::Arc;
use std::time::Duration;

use libpulse::callbacks::ListResult;
use libpulse::context::introspect::{SinkInfo, SinkInputInfo, SourceInfo, SourceOutputInfo};
use libpulse::context::subscribe::InterestMaskSet;
use libpulse::context::{Context, FlagSet, State};
use libpulse::error::{Code, PAErr};
use libpulse::mainloop::api::Mainloop as _;
use libpulse::mainloop::events::io::FlagSet as IoFlagSet;
use libpulse::mainloop::standard::{IterateResult, Mainloop};
use libpulse::proplist::Proplist;
use libpulse::volume::{ChannelVolumes, Volume};
use libpulse_binding as libpulse;
use nexus_core::{Error, Result};
use tokio::sync::{Notify, mpsc, oneshot};

use crate::model::{self, Device, Kind, Snapshot, Target};
use crate::volume::Levels;

const CLIENT_NAME: &str = "NEXUS OS";
/// A local server answers within milliseconds. This is for one that hangs.
const TIMEOUT: Duration = Duration::from_secs(3);

#[derive(Debug)]
pub enum Change {
    Volume {
        target: Target,
        levels: Vec<u32>,
    },
    Muted {
        target: Target,
        muted: bool,
    },
    /// Makes this device the default one.
    Default {
        kind: Kind,
        name: String,
    },
    /// Connects a stream to another device.
    Move {
        stream: Target,
        device: u32,
    },
}

#[derive(Debug)]
enum Request {
    Snapshot(oneshot::Sender<Result<Snapshot>>),
    Change(Change, oneshot::Sender<Result<()>>),
}

/// A connection that was established. It never reconnects.
#[derive(Clone, Debug)]
pub struct Pulse {
    requests: mpsc::UnboundedSender<Request>,
    wake: Arc<Wake>,
}

/// Interrupts poll in the thread, also when the last [`Pulse`] is dropped.
#[derive(Debug)]
struct Wake(UnixStream);

impl Wake {
    fn wake(&self) {
        // A full pipe wakes the thread too, and a closed one has no thread.
        let _ = (&self.0).write(&[0]);
    }
}

impl Drop for Wake {
    fn drop(&mut self) {
        self.wake();
    }
}

impl Pulse {
    /// Connects and subscribes. `changed` is notified after every change.
    pub async fn connect(server: Option<String>, changed: Arc<Notify>) -> Result<Self> {
        let (wake, woken) = UnixStream::pair()?;
        wake.set_nonblocking(true)?;
        woken.set_nonblocking(true)?;
        let (requests, receiver) = mpsc::unbounded_channel();
        let (ready, connected) = oneshot::channel();
        let pulse = Self {
            requests,
            wake: Arc::new(Wake(wake)),
        };
        std::thread::Builder::new()
            .name("nexus-audio".into())
            .spawn(move || {
                if let Err(error) = run(server.as_deref(), changed, receiver, woken, ready) {
                    tracing::debug!(%error, "the connection to the sound server ended");
                }
            })?;
        match tokio::time::timeout(TIMEOUT, connected).await {
            Ok(Ok(result)) => result.map(|()| pulse),
            Ok(Err(_)) => Err(unreachable_server()),
            Err(_) => Err(no_answer()),
        }
    }

    /// Resolves when the connection has ended.
    pub async fn closed(&self) {
        self.requests.closed().await;
    }

    pub async fn snapshot(&self) -> Result<Snapshot> {
        self.request(Request::Snapshot).await
    }

    /// Returns when the server has applied the change.
    pub async fn change(&self, change: Change) -> Result<()> {
        self.request(|reply| Request::Change(change, reply)).await
    }

    async fn request<T>(
        &self,
        request: impl FnOnce(oneshot::Sender<Result<T>>) -> Request,
    ) -> Result<T> {
        let (reply, answer) = oneshot::channel();
        self.requests
            .send(request(reply))
            .map_err(|_| unreachable_server())?;
        self.wake.wake();
        // libpulse forgets its callbacks when the connection breaks, so the
        // reply may never be dropped. Watch the connection as well.
        tokio::select! {
            biased;
            answer = answer => answer.unwrap_or_else(|_| Err(unreachable_server())),
            () = self.closed() => Err(unreachable_server()),
            () = tokio::time::sleep(TIMEOUT) => Err(no_answer()),
        }
    }
}

fn unreachable_server() -> Error {
    Error::NotAvailable("the sound server is not running".into())
}

fn no_answer() -> Error {
    Error::NotAvailable("the sound server does not answer".into())
}

fn error_from(error: PAErr) -> Error {
    let text = format!("sound server: {error}");
    match Code::try_from(error) {
        Ok(Code::NoEntity) => Error::NotFound(text),
        Ok(Code::Access | Code::AuthKey) => Error::NotAuthorized(text),
        Ok(Code::Invalid) => Error::InvalidArgument(text),
        Ok(Code::Busy) => Error::Busy(text),
        Ok(Code::ConnectionRefused | Code::ConnectionTerminated | Code::InvalidServer) => {
            Error::NotAvailable(text)
        }
        _ => Error::Failed(text),
    }
}

/// The thread of one connection.
fn run(
    server: Option<&str>,
    changed: Arc<Notify>,
    mut requests: mpsc::UnboundedReceiver<Request>,
    woken: UnixStream,
    ready: oneshot::Sender<Result<()>>,
) -> Result<()> {
    let mut ready = Some(ready);
    let result = serve(server, changed, &mut requests, &woken, &mut ready);
    if let (Some(ready), Err(error)) = (ready, &result) {
        let _ = ready.send(Err(error.clone()));
    }
    result
}

fn serve(
    server: Option<&str>,
    changed: Arc<Notify>,
    requests: &mut mpsc::UnboundedReceiver<Request>,
    woken: &UnixStream,
    ready: &mut Option<oneshot::Sender<Result<()>>>,
) -> Result<()> {
    let failed = || Error::Failed("libpulse could not be set up".into());
    let mut mainloop = Mainloop::new().ok_or_else(failed)?;
    let mut pipe = woken.try_clone()?;
    // Draining is all that is needed: the loop below looks at the requests
    // after every iteration.
    let _wake_event = mainloop
        .new_io_event(
            woken.as_raw_fd(),
            IoFlagSet::INPUT,
            Box::new(move |_, _, _| {
                let mut buffer = [0; 64];
                while pipe.read(&mut buffer).is_ok_and(|count| count > 0) {}
            }),
        )
        .ok_or_else(failed)?;

    let context = Rc::new(RefCell::new(
        Context::new(&mainloop, CLIENT_NAME).ok_or_else(failed)?,
    ));
    // The user session starts the server. A client must not.
    context
        .borrow_mut()
        .connect(server, FlagSet::NOAUTOSPAWN, None)
        .map_err(error_from)?;

    let mut connected = false;
    loop {
        match mainloop.iterate(true) {
            IterateResult::Success(_) => {}
            IterateResult::Quit(_) => return Ok(()),
            IterateResult::Err(error) => return Err(error_from(error)),
        }
        let state = context.borrow().get_state();
        match state {
            State::Ready if !connected => {
                connected = true;
                subscribe(&context, changed.clone());
                if let Some(ready) = ready.take() {
                    let _ = ready.send(Ok(()));
                }
            }
            State::Failed | State::Terminated => {
                return Err(error_from(context.borrow().errno()));
            }
            _ => {}
        }
        loop {
            match requests.try_recv() {
                // Nobody has a handle before the connection is ready.
                Ok(request) => handle(&context, request),
                Err(mpsc::error::TryRecvError::Empty) => break,
                Err(mpsc::error::TryRecvError::Disconnected) => return Ok(()),
            }
        }
    }
}

type SharedContext = Rc<RefCell<Context>>;

/// The server handles requests in order, so whoever asks for a snapshot after
/// this misses no change.
fn subscribe(context: &SharedContext, changed: Arc<Notify>) {
    let mut context = context.borrow_mut();
    context.set_subscribe_callback(Some(Box::new(move |_, _, _| changed.notify_one())));
    let facilities = InterestMaskSet::SINK
        | InterestMaskSet::SOURCE
        | InterestMaskSet::SINK_INPUT
        | InterestMaskSet::SOURCE_OUTPUT
        | InterestMaskSet::SERVER;
    context.subscribe(facilities, |success| {
        if !success {
            tracing::warn!("the sound server does not report changes");
        }
    });
}

fn handle(context: &SharedContext, request: Request) {
    match request {
        Request::Snapshot(reply) => request_snapshot(context, reply),
        Request::Change(change, reply) => request_change(context, change, reply),
    }
}

fn request_change(context: &SharedContext, change: Change, reply: oneshot::Sender<Result<()>>) {
    // libpulse refuses this without calling back.
    if matches!(&change, Change::Volume { levels, .. } if levels.is_empty()) {
        let _ = reply.send(Err(Error::Failed("this has no volume control".into())));
        return;
    }
    let mut reply = Some(reply);
    let weak = Rc::downgrade(context);
    let done = move |success: bool| {
        let Some(reply) = reply.take() else { return };
        let result = if success {
            Ok(())
        } else {
            // Callbacks run inside the main loop, where nothing borrows this.
            Err(weak.upgrade().map_or_else(unreachable_server, |context| {
                error_from(context.borrow().errno())
            }))
        };
        let _ = reply.send(result);
    };
    let mut server = context.borrow().introspect();
    // Dropping the returned operation does not cancel it.
    match change {
        Change::Volume { target, levels } => {
            let volumes = channel_volumes(&levels);
            let (id, done) = (target.id, Some(Box::new(done) as Box<dyn FnMut(bool)>));
            match target.kind {
                Kind::Output => server.set_sink_volume_by_index(id, &volumes, done),
                Kind::Input => server.set_source_volume_by_index(id, &volumes, done),
                Kind::Playback => server.set_sink_input_volume(id, &volumes, done),
                Kind::Capture => server.set_source_output_volume(id, &volumes, done),
            };
        }
        Change::Muted { target, muted } => {
            let (id, done) = (target.id, Some(Box::new(done) as Box<dyn FnMut(bool)>));
            match target.kind {
                Kind::Output => server.set_sink_mute_by_index(id, muted, done),
                Kind::Input => server.set_source_mute_by_index(id, muted, done),
                Kind::Playback => server.set_sink_input_mute(id, muted, done),
                Kind::Capture => server.set_source_output_mute(id, muted, done),
            };
        }
        Change::Default { kind, name } => {
            let mut context = context.borrow_mut();
            match kind {
                Kind::Output | Kind::Playback => context.set_default_sink(&name, done),
                Kind::Input | Kind::Capture => context.set_default_source(&name, done),
            };
        }
        Change::Move { stream, device } => {
            let done = Some(Box::new(done) as Box<dyn FnMut(bool)>);
            match stream.kind {
                Kind::Output | Kind::Playback => {
                    server.move_sink_input_by_index(stream.id, device, done)
                }
                Kind::Input | Kind::Capture => {
                    server.move_source_output_by_index(stream.id, device, done)
                }
            };
        }
    }
}

fn channel_volumes(levels: &[u32]) -> ChannelVolumes {
    let mut volumes = ChannelVolumes::default();
    let count = levels.len().min(ChannelVolumes::CHANNELS_MAX.into());
    volumes.set_len(count as u8);
    for (volume, level) in volumes.get_mut().iter_mut().zip(levels) {
        *volume = Volume(*level);
    }
    volumes
}

fn levels(volumes: &ChannelVolumes) -> Levels {
    Levels::new(volumes.get().iter().map(|volume| volume.0).collect())
}

/// Collects the answers that make up one snapshot.
struct Collector {
    snapshot: Snapshot,
    missing: u8,
    reply: Option<oneshot::Sender<Result<Snapshot>>>,
}

type SharedCollector = Rc<RefCell<Collector>>;

impl Collector {
    fn answered(&mut self) {
        self.missing = self.missing.saturating_sub(1);
        if self.missing == 0
            && let Some(reply) = self.reply.take()
        {
            let _ = reply.send(Ok(std::mem::take(&mut self.snapshot)));
        }
    }

    fn fail(&mut self, error: Error) {
        if let Some(reply) = self.reply.take() {
            let _ = reply.send(Err(error));
        }
    }
}

fn request_snapshot(context: &SharedContext, reply: oneshot::Sender<Result<Snapshot>>) {
    let collector = Rc::new(RefCell::new(Collector {
        snapshot: Snapshot::default(),
        missing: 5,
        reply: Some(reply),
    }));
    let server = context.borrow().introspect();
    let shared = collector.clone();
    server.get_server_info(move |info| {
        let mut collector = shared.borrow_mut();
        let name =
            |name: &Option<std::borrow::Cow<'_, str>>| name.as_deref().unwrap_or("").to_owned();
        collector.snapshot.default_output = name(&info.default_sink_name);
        collector.snapshot.default_input = name(&info.default_source_name);
        collector.answered();
    });
    let shared = collector.clone();
    server.get_sink_info_list(move |item| collect(&shared, item, add_sink));
    let shared = collector.clone();
    server.get_source_info_list(move |item| collect(&shared, item, add_source));
    let shared = collector.clone();
    server.get_sink_input_info_list(move |item| collect(&shared, item, add_playback));
    server.get_source_output_info_list(move |item| collect(&collector, item, add_capture));
}

fn collect<T>(shared: &SharedCollector, item: ListResult<&T>, add: fn(&mut Snapshot, &T)) {
    let mut collector = shared.borrow_mut();
    match item {
        ListResult::Item(item) => add(&mut collector.snapshot, item),
        ListResult::End => collector.answered(),
        ListResult::Error => {
            collector.fail(Error::Failed("the sound server gave no list".into()));
        }
    }
}

fn add_sink(snapshot: &mut Snapshot, info: &SinkInfo<'_>) {
    let target = Target {
        kind: Kind::Output,
        id: info.index,
    };
    let (name, description) = (info.name.as_deref(), info.description.as_deref());
    add_device(
        snapshot,
        target,
        name,
        description,
        &info.volume,
        info.mute,
        false,
    );
}

fn add_source(snapshot: &mut Snapshot, info: &SourceInfo<'_>) {
    let target = Target {
        kind: Kind::Input,
        id: info.index,
    };
    let (name, description) = (info.name.as_deref(), info.description.as_deref());
    let monitor = info.monitor_of_sink.is_some();
    add_device(
        snapshot,
        target,
        name,
        description,
        &info.volume,
        info.mute,
        monitor,
    );
}

fn add_device(
    snapshot: &mut Snapshot,
    target: Target,
    name: Option<&str>,
    description: Option<&str>,
    volume: &ChannelVolumes,
    muted: bool,
    monitor: bool,
) {
    let name = name.unwrap_or_default();
    snapshot.devices.push(Device {
        target,
        name: name.to_owned(),
        description: description
            .filter(|text| !text.is_empty())
            .unwrap_or(name)
            .to_owned(),
        levels: levels(volume),
        muted,
        shown: model::shows_device(name, monitor),
    });
}

fn add_playback(snapshot: &mut Snapshot, info: &SinkInputInfo<'_>) {
    let target = Target {
        kind: Kind::Playback,
        id: info.index,
    };
    let volume = info.has_volume.then_some(&info.volume);
    let name = info.name.as_deref();
    add_stream(
        snapshot,
        target,
        info.sink,
        volume,
        info.mute,
        name,
        &info.proplist,
    );
}

fn add_capture(snapshot: &mut Snapshot, info: &SourceOutputInfo<'_>) {
    let target = Target {
        kind: Kind::Capture,
        id: info.index,
    };
    let volume = info.has_volume.then_some(&info.volume);
    let name = info.name.as_deref();
    add_stream(
        snapshot,
        target,
        info.source,
        volume,
        info.mute,
        name,
        &info.proplist,
    );
}

fn add_stream(
    snapshot: &mut Snapshot,
    target: Target,
    device: u32,
    volume: Option<&ChannelVolumes>,
    muted: bool,
    name: Option<&str>,
    properties: &Proplist,
) {
    let levels = volume.map(levels).unwrap_or_default();
    let property = |key: &str| properties.get_str(key);
    snapshot
        .streams
        .extend(model::stream(target, device, levels, muted, name, property));
}
