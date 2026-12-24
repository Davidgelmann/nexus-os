//! The object on the session bus, its state and its jobs.

use std::path::Path;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex, MutexGuard, PoisonError};
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};

use futures_util::stream::{self, BoxStream, StreamExt};
use nexus_core::jobs::{Event, Job, Jobs, finished_arguments};
use nexus_core::{Context, Dict, Error, Result, dict};
use tokio::sync::{Notify, mpsc};
use tokio_util::sync::CancellationToken;
use zbus::object_server::SignalEmitter;
use zbus::proxy::CacheProperties;
use zbus::{MatchRule, MessageStream, interface};

use crate::apt::{self, Candidate};
use crate::packagekit::{
    self as pk, NAME, OFFLINE_INTERFACE, OfflineProxy, PackageKitProxy, TRANSACTION_INTERFACE,
};
use crate::transaction::{self, Outcome, Package, Progress, Request};
use crate::{Options, PATH, reboot};

/// How often and after which time a list that could not be read is tried again.
const RETRIES: u32 = 3;
const RETRY_DELAY: Duration = Duration::from_secs(10);
/// Signals this close together cause one update of the state.
const COALESCE: Duration = Duration::from_millis(200);

#[derive(Clone, Debug, PartialEq)]
struct Update {
    /// The PackageKit package ID: name;version;architecture;origin.
    id: String,
    summary: String,
    kind: &'static str,
}

impl Update {
    fn part(&self, index: usize) -> &str {
        self.id.split(';').nth(index).unwrap_or_default()
    }

    fn candidate(&self) -> Candidate<'_> {
        Candidate {
            name: self.part(0),
            version: self.part(1),
            architecture: self.part(2),
        }
    }

    fn to_dict(&self) -> Dict {
        dict! {
            "id" => self.id.as_str(),
            "name" => self.part(0),
            "version" => self.part(1),
            "architecture" => self.part(2),
            "summary" => self.summary.as_str(),
            "kind" => self.kind,
        }
    }
}

/// The updates in the answer to `GetUpdates`, sorted by name.
fn updates_from(packages: Vec<Package>) -> Vec<Update> {
    let mut updates: Vec<_> = packages
        .into_iter()
        .filter_map(|package| {
            Some(Update {
                kind: pk::update_kind(package.info)?,
                id: package.id,
                summary: package.summary,
            })
        })
        .collect();
    updates.sort_by(|a, b| a.id.cmp(&b.id));
    updates.dedup_by(|a, b| a.id == b.id);
    updates
}

#[derive(Clone, Debug, Default, PartialEq)]
struct State {
    available: bool,
    updates: Vec<Update>,
    last_checked: i64,
    reboot_required: bool,
    offline_prepared: bool,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum Work {
    Check,
    Install,
    PrepareOffline,
    /// Prepares again what a change of the package lists has undone.
    RestoreOffline,
}

impl Work {
    fn kind(self) -> &'static str {
        match self {
            Self::Check => "check",
            Self::Install => "install",
            Self::PrepareOffline | Self::RestoreOffline => "prepare-offline",
        }
    }
}

/// Spaces out the attempts to restore an offline update. Without network,
/// PackageKit drops the prepared updates every two seconds after a package
/// change, and an immediate answer to each would never end.
#[derive(Debug, Default)]
struct Backoff {
    last: Option<Instant>,
    repeats: u32,
    /// A task already waits for the next attempt.
    waiting: bool,
}

impl Backoff {
    const LONGEST: Duration = Duration::from_secs(3600);

    fn pause(&self) -> Duration {
        Duration::from_secs(60 << self.repeats.min(6)).min(Self::LONGEST)
    }

    /// The time until the next attempt may start.
    fn delay(&self, now: Instant) -> Duration {
        self.last.map_or(Duration::ZERO, |last| {
            (last + self.pause()).saturating_duration_since(now)
        })
    }

    fn started(&mut self, now: Instant) {
        let recent = |last: Instant| now.duration_since(last) < 2 * Self::LONGEST;
        self.repeats = if self.last.is_some_and(recent) {
            self.repeats.saturating_add(1)
        } else {
            0
        };
        self.last = Some(now);
    }
}

struct Service {
    context: Context,
    options: Options,
    jobs: Jobs,
    state: Mutex<State>,
    /// Makes "no job runs" and "start one" a single step.
    starting: Mutex<()>,
    /// Held while PackageKit works for us, so that lists are not read
    /// in the middle of an installation.
    working: tokio::sync::Mutex<()>,
    /// Orders the reads of the offline state.
    offline: tokio::sync::Mutex<()>,
    /// Whether the running job can be cancelled at this moment.
    cancellable: AtomicBool,
    cancellable_changed: Notify,
    /// The user wants the updates to install during the next restart.
    keep_offline: AtomicBool,
    restores: Mutex<Backoff>,
    /// A transaction asked for a restart. Holds until this service ends.
    restart_requested: AtomicBool,
    reload: Notify,
}

struct Updates {
    service: Arc<Service>,
}

#[interface(name = "io.github.davidgelmann.Nexus1.Updates")]
impl Updates {
    #[zbus(property)]
    fn available(&self) -> bool {
        self.service.state().available
    }

    #[zbus(property)]
    fn updates(&self) -> Vec<Dict> {
        let state = self.service.state();
        state.updates.iter().map(Update::to_dict).collect()
    }

    #[zbus(property)]
    fn last_checked(&self) -> i64 {
        self.service.state().last_checked
    }

    #[zbus(property)]
    fn reboot_required(&self) -> bool {
        self.service.state().reboot_required
    }

    #[zbus(property)]
    fn offline_prepared(&self) -> bool {
        self.service.state().offline_prepared
    }

    #[zbus(property)]
    fn jobs(&self) -> Vec<Dict> {
        self.service.job_list()
    }

    #[zbus(out_args("job"))]
    async fn check(&self) -> Result<String> {
        self.service.begin(Work::Check)
    }

    #[zbus(out_args("job"))]
    async fn install(&self) -> Result<String> {
        self.service.begin(Work::Install)
    }

    #[zbus(out_args("job"))]
    async fn prepare_offline(&self) -> Result<String> {
        self.service.begin(Work::PrepareOffline)
    }

    async fn cancel_offline(&self) -> Result<()> {
        self.service.cancel_offline().await
    }

    async fn cancel_job(&self, job: String) -> Result<()> {
        self.service.cancel_job(&job)
    }

    #[zbus(signal)]
    async fn job_progress(
        emitter: &SignalEmitter<'_>,
        job: &str,
        fraction: f64,
        stage: &str,
    ) -> zbus::Result<()>;

    #[zbus(signal)]
    async fn job_finished(
        emitter: &SignalEmitter<'_>,
        job: &str,
        success: bool,
        error: &str,
        message: &str,
    ) -> zbus::Result<()>;
}

pub async fn start(context: &Context, options: Options) -> Result<()> {
    let (jobs, events) = Jobs::new();
    let service = Arc::new(Service {
        context: context.clone(),
        options,
        jobs,
        state: Mutex::default(),
        starting: Mutex::default(),
        working: tokio::sync::Mutex::default(),
        offline: tokio::sync::Mutex::default(),
        cancellable: AtomicBool::new(true),
        cancellable_changed: Notify::new(),
        keep_offline: AtomicBool::new(false),
        restores: Mutex::default(),
        restart_requested: AtomicBool::new(false),
        reload: Notify::new(),
    });
    let object = Updates {
        service: service.clone(),
    };
    context.session.object_server().at(PATH, object).await?;
    tokio::spawn(service.clone().report_jobs(events));
    tokio::spawn(service.clone().reload_on_demand());
    // Reads the first state after the watches exist, so no change is missed.
    let changes = service.changes().await?;
    tokio::spawn(service.watch(changes));
    Ok(())
}

/// What the system reports.
#[derive(Clone, Copy, Debug)]
enum Change {
    Updates,
    Offline,
    Owner { present: bool },
    RebootFile,
    RestartRequested,
}

/// The changes since the last look, merged.
#[derive(Debug, Default)]
struct Pending {
    updates: bool,
    offline: bool,
    owner: Option<bool>,
}

impl Service {
    fn state(&self) -> MutexGuard<'_, State> {
        self.state.lock().unwrap_or_else(PoisonError::into_inner)
    }

    // --- Watching ---

    async fn changes(&self) -> Result<BoxStream<'static, Change>> {
        let system = &self.context.system;
        let daemon = PackageKitProxy::builder(system)
            .cache_properties(CacheProperties::No)
            .build()
            .await?;
        let bus = zbus::fdo::DBusProxy::new(system).await?;
        let properties = zbus::fdo::PropertiesProxy::builder(system)
            .destination(NAME)
            .path(pk::PATH)
            .build()
            .await?;
        // Other programs install packages through PackageKit too.
        let restarts = MatchRule::builder()
            .msg_type(zbus::message::Type::Signal)
            .sender(NAME)
            .interface(TRANSACTION_INTERFACE)
            .member("RequireRestart")
            .build()?;
        let mut all: Vec<BoxStream<'static, Change>> = vec![
            daemon
                .receive_updates_changed()
                .await?
                .map(|_| Change::Updates)
                .boxed(),
            daemon
                .receive_repo_list_changed()
                .await?
                .map(|_| Change::Updates)
                .boxed(),
            daemon
                .receive_installed_changed()
                .await?
                .map(|_| Change::Updates)
                .boxed(),
            properties
                .receive_properties_changed()
                .await?
                .filter_map(async |signal| {
                    let args = signal.args().ok()?;
                    (args.interface_name() == OFFLINE_INTERFACE).then_some(Change::Offline)
                })
                .boxed(),
            bus.receive_name_owner_changed_with_args(&[(0, NAME)])
                .await?
                .filter_map(async |signal| {
                    let present = signal.args().ok()?.new_owner().is_some();
                    Some(Change::Owner { present })
                })
                .boxed(),
            MessageStream::for_match_rule(restarts, system, None)
                .await?
                .filter_map(async |signal| {
                    let (restart, _): (u32, String) = signal.ok()?.body().deserialize().ok()?;
                    pk::is_system_restart(restart).then_some(Change::RestartRequested)
                })
                .boxed(),
        ];
        match reboot::changes(&self.options.reboot_required) {
            Ok(changes) => all.push(changes.map(|()| Change::RebootFile).boxed()),
            Err(error) => tracing::warn!(%error, "cannot watch for required restarts"),
        }
        Ok(stream::select_all(all).boxed())
    }

    async fn watch(self: Arc<Self>, mut changes: BoxStream<'static, Change>) {
        self.refresh_reboot().await;
        self.reload.notify_one();
        while let Some(first) = changes.next().await {
            let mut pending = Pending::default();
            self.note(first, &mut pending).await;
            let mut end = std::pin::pin!(tokio::time::sleep(COALESCE));
            loop {
                tokio::select! {
                    Some(change) = changes.next() => self.note(change, &mut pending).await,
                    () = &mut end => break,
                }
            }
            self.react(pending).await;
        }
        tracing::warn!("the connection to the system bus is closed");
    }

    async fn note(&self, change: Change, pending: &mut Pending) {
        match change {
            Change::Updates => pending.updates = true,
            Change::Offline => pending.offline = true,
            Change::Owner { present } => pending.owner = Some(present),
            Change::RebootFile => self.refresh_reboot().await,
            Change::RestartRequested => {
                self.restart_requested.store(true, Ordering::Relaxed);
                self.refresh_reboot().await;
            }
        }
    }

    async fn react(self: &Arc<Self>, pending: Pending) {
        if pending.owner == Some(false) {
            // PackageKit ends after some idle minutes and starts on demand.
            // It counts as gone only if it cannot start again.
            if !self.can_start().await {
                self.apply(|state| {
                    *state = State {
                        reboot_required: state.reboot_required,
                        ..State::default()
                    }
                })
                .await;
            }
            return;
        }
        if pending.offline || pending.owner.is_some() {
            if let Err(error) = self.refresh_offline().await {
                tracing::warn!(%error, "cannot read the state of offline updates");
            }
            self.restore_if_lost();
        }
        if pending.updates || pending.owner.is_some() {
            self.reload.notify_one();
        }
    }

    async fn can_start(&self) -> bool {
        let names = async {
            zbus::fdo::DBusProxy::new(&self.context.system)
                .await?
                .list_activatable_names()
                .await
                .map_err(zbus::Error::from)
        };
        match names.await {
            Ok(names) => names.iter().any(|name| name.as_str() == NAME),
            Err(error) => {
                tracing::warn!(%error, "cannot ask the bus for its services");
                false
            }
        }
    }

    async fn reload_on_demand(self: Arc<Self>) {
        let mut failures = 0;
        loop {
            tokio::select! {
                () = self.reload.notified() => {}
                () = tokio::time::sleep(RETRY_DELAY), if (1..=RETRIES).contains(&failures) => {}
            }
            let _working = self.working.lock().await;
            match self.load(&CancellationToken::new()).await {
                Ok(()) => {
                    failures = 0;
                    self.restore_if_lost();
                }
                Err(Error::NotAvailable(reason)) => {
                    failures = 0;
                    tracing::info!(reason, "PackageKit is not available");
                    self.apply(|state| state.available = false).await;
                }
                Err(error) => {
                    failures += 1;
                    tracing::warn!(%error, "cannot read the updates");
                }
            }
        }
    }

    // --- Reading the state ---

    /// Reads everything PackageKit knows. The caller holds `working`.
    async fn load(&self, cancel: &CancellationToken) -> Result<()> {
        let daemon = PackageKitProxy::builder(&self.context.system)
            .cache_properties(CacheProperties::No)
            .build()
            .await?;
        let elapsed = daemon
            .get_time_since_action(pk::ROLE_REFRESH_CACHE)
            .await
            .map_err(pk::call_error)?;
        let checked = last_checked(elapsed, SystemTime::now());
        self.apply(|state| {
            state.available = true;
            // Both clocks have whole seconds, so the result varies a little.
            if checked.abs_diff(state.last_checked) > 2 {
                state.last_checked = checked;
            }
        })
        .await;
        let request = Request::GetUpdates;
        let system = &self.context.system;
        let outcome = transaction::run(system, request, false, cancel, &mut |_| {}).await?;
        let mut updates = updates_from(outcome.packages);
        if daemon.backend_name().await.map_err(pk::call_error)? == "apt" {
            mark_security(&self.options.apt_cache, &mut updates).await;
        }
        self.apply(|state| state.updates = updates).await;
        self.refresh_offline().await
    }

    /// Reads whether updates wait for the next restart.
    async fn refresh_offline(&self) -> Result<()> {
        let _order = self.offline.lock().await;
        let proxy = self.offline_proxy().await?;
        let prepared = proxy.update_prepared().await.map_err(pk::call_error)?;
        let triggered = proxy.update_triggered().await.map_err(pk::call_error)?;
        if prepared {
            // Prepared but not triggered: someone has cancelled it. If the
            // preparation itself is gone, new package lists have undone it
            // and `keep_offline` still tells what the user wants.
            self.keep_offline.store(triggered, Ordering::Relaxed);
        }
        self.apply(|state| state.offline_prepared = prepared && triggered)
            .await;
        Ok(())
    }

    async fn offline_proxy(&self) -> Result<OfflineProxy<'static>> {
        Ok(OfflineProxy::builder(&self.context.system)
            .cache_properties(CacheProperties::No)
            .build()
            .await?)
    }

    async fn refresh_reboot(&self) {
        let file = tokio::fs::try_exists(&self.options.reboot_required).await;
        let required = file.unwrap_or(false) || self.restart_requested.load(Ordering::Relaxed);
        self.apply(|state| state.reboot_required = required).await;
    }

    /// Changes the state and announces what is different.
    async fn apply(&self, change: impl FnOnce(&mut State)) {
        let (before, after) = {
            let mut state = self.state();
            let before = state.clone();
            change(&mut state);
            (before, state.clone())
        };
        if before == after {
            return;
        }
        let announced = async {
            let server = self.context.session.object_server();
            let object = server.interface::<_, Updates>(PATH).await?;
            let (updates, emitter) = (object.get().await, object.signal_emitter());
            if before.available != after.available {
                updates.available_changed(emitter).await?;
            }
            if before.updates != after.updates {
                updates.updates_changed(emitter).await?;
            }
            if before.last_checked != after.last_checked {
                updates.last_checked_changed(emitter).await?;
            }
            if before.reboot_required != after.reboot_required {
                updates.reboot_required_changed(emitter).await?;
            }
            if before.offline_prepared != after.offline_prepared {
                updates.offline_prepared_changed(emitter).await?;
            }
            Ok::<_, zbus::Error>(())
        };
        if let Err(error) = announced.await {
            tracing::warn!(%error, "cannot announce a change");
        }
    }

    // --- Jobs ---

    fn job_list(&self) -> Vec<Dict> {
        let now = self.cancellable.load(Ordering::Relaxed);
        let mut jobs = self.jobs.list();
        for job in &mut jobs {
            job.insert("cancellable".to_owned(), dict::value(now));
        }
        jobs
    }

    async fn report_jobs(self: Arc<Self>, mut events: mpsc::UnboundedReceiver<Event>) {
        loop {
            let event = tokio::select! {
                event = events.recv() => match event {
                    Some(event) => event,
                    None => return,
                },
                () = self.cancellable_changed.notified() => Event::ListChanged,
            };
            if let Err(error) = self.report(event).await {
                tracing::warn!(%error, "cannot report a job");
            }
        }
    }

    async fn report(&self, event: Event) -> zbus::Result<()> {
        let server = self.context.session.object_server();
        let object = server.interface::<_, Updates>(PATH).await?;
        match event {
            Event::ListChanged => {
                let updates = object.get().await;
                updates.jobs_changed(object.signal_emitter()).await
            }
            Event::Progress {
                job,
                fraction,
                stage,
            } => object.job_progress(&job, fraction, &stage).await,
            Event::Finished { job, result } => {
                let (success, error, message) = finished_arguments(&result);
                object.job_finished(&job, success, &error, &message).await
            }
        }
    }

    fn set_cancellable(&self, cancellable: bool) {
        if self.cancellable.swap(cancellable, Ordering::Relaxed) != cancellable {
            self.cancellable_changed.notify_one();
        }
    }

    fn begin(self: &Arc<Self>, work: Work) -> Result<String> {
        if !self.state().available {
            return Err(Error::NotAvailable("PackageKit is not available".into()));
        }
        let job = {
            let _starting = self.starting.lock().unwrap_or_else(PoisonError::into_inner);
            let job = self.jobs.start_exclusive(work.kind(), true)?;
            self.cancellable.store(true, Ordering::Relaxed);
            job
        };
        let id = job.id().to_owned();
        tokio::spawn(self.clone().perform(job, work));
        Ok(id)
    }

    fn cancel_job(&self, id: &str) -> Result<()> {
        let running = !self.jobs.list().is_empty();
        if running && !self.cancellable.load(Ordering::Relaxed) {
            return Err(Error::Busy("this job cannot be cancelled now".into()));
        }
        self.jobs.cancel(id)
    }

    /// Prepares the offline update again if new package lists have undone it.
    fn restore_if_lost(self: &Arc<Self>) {
        let state = self.state().clone();
        if !self.keep_offline.load(Ordering::Relaxed) || state.offline_prepared || !state.available
        {
            return;
        }
        let mut restores = self.restores.lock().unwrap_or_else(PoisonError::into_inner);
        let now = Instant::now();
        let delay = restores.delay(now);
        if delay.is_zero() {
            // A running job calls this again when it ends.
            if let Ok(job) = self.begin(Work::RestoreOffline) {
                restores.started(now);
                tracing::info!(job, "the prepared updates are outdated, preparing again");
            }
        } else if !restores.waiting {
            restores.waiting = true;
            let service = self.clone();
            tokio::spawn(async move {
                tokio::time::sleep(delay).await;
                service
                    .restores
                    .lock()
                    .unwrap_or_else(PoisonError::into_inner)
                    .waiting = false;
                service.restore_if_lost();
            });
        }
    }

    async fn perform(self: Arc<Self>, mut job: Job, work: Work) {
        let cancel = job.cancel_token();
        let result = tokio::select! {
            _working = self.working.lock() => self.work(&mut job, work, &cancel).await,
            () = cancel.cancelled() => Err(cancelled()),
        };
        // Outside a transaction nothing keeps the next job from cancelling.
        self.set_cancellable(true);
        if let Err(Error::NotAvailable(_)) = &result {
            self.reload.notify_one();
        }
        job.finish(result);
        self.restore_if_lost();
    }

    async fn work(&self, job: &mut Job, work: Work, cancel: &CancellationToken) -> Result<()> {
        match work {
            Work::Check => {
                let refreshed = self.transact(job, Request::Refresh, true, cancel).await;
                if refreshed.is_err() {
                    // One broken source fails the job, but the others can
                    // have new lists.
                    self.reload.notify_one();
                }
                refreshed?;
                self.load(cancel).await?;
                let lost = !self.state().offline_prepared;
                if lost && self.keep_offline.load(Ordering::Relaxed) {
                    // The lists are new, which is what the caller asked for.
                    if let Err(error) = self.prepare(job, false, cancel).await {
                        self.give_up_offline(&error);
                    }
                }
                Ok(())
            }
            Work::Install => {
                let package_ids = self.installable(job, cancel).await?;
                if package_ids.is_empty() {
                    return Ok(());
                }
                let request = Request::Update {
                    package_ids: &package_ids,
                    only_download: false,
                };
                let outcome = self.transact(job, request, true, cancel).await?;
                if outcome.restart {
                    self.restart_requested.store(true, Ordering::Relaxed);
                }
                self.keep_offline.store(false, Ordering::Relaxed);
                self.refresh_reboot().await;
                // The packages are installed, whatever happens to the lists.
                if let Err(error) = self.load(&CancellationToken::new()).await {
                    tracing::warn!(%error, "cannot read the updates after installing");
                }
                Ok(())
            }
            Work::PrepareOffline => self.prepare(job, true, cancel).await,
            Work::RestoreOffline => {
                let result = self.prepare(job, false, cancel).await;
                if let Err(error) = &result {
                    self.give_up_offline(error);
                }
                match result {
                    // Another program has installed them in the meantime.
                    Err(Error::NotFound(_)) => Ok(()),
                    result => result,
                }
            }
        }
    }

    fn give_up_offline(&self, error: &Error) {
        tracing::warn!(%error, "the updates are no longer prepared for the next restart");
        self.keep_offline.store(false, Ordering::Relaxed);
    }

    /// The IDs of all updates that can be installed, freshly read because
    /// PackageKit refuses outdated ones. New dependencies are left out:
    /// apt adds them itself and then knows that they were not chosen by hand.
    async fn installable(&self, job: &mut Job, cancel: &CancellationToken) -> Result<Vec<String>> {
        job.progress(-1.0, "preparing");
        self.load(cancel).await?;
        if cancel.is_cancelled() {
            return Err(cancelled());
        }
        let state = self.state();
        let updates = state.updates.iter();
        Ok(updates
            .filter(|update| update.kind != "blocked")
            .map(|update| update.id.clone())
            .collect())
    }

    async fn prepare(
        &self,
        job: &mut Job,
        interactive: bool,
        cancel: &CancellationToken,
    ) -> Result<()> {
        let mut attempts = 2;
        loop {
            let package_ids = self.installable(job, cancel).await?;
            if package_ids.is_empty() {
                return Err(Error::NotFound("there are no updates to prepare".into()));
            }
            let request = Request::Update {
                package_ids: &package_ids,
                only_download: true,
            };
            self.transact(job, request, interactive, cancel).await?;
            if cancel.is_cancelled() {
                return Err(cancelled());
            }
            self.set_cancellable(false);
            job.progress(-1.0, "finishing");
            let offline = self.offline_proxy().await?;
            let result = if interactive {
                offline.trigger("reboot").await
            } else {
                offline.trigger_quietly("reboot").await
            };
            self.refresh_offline().await?;
            self.set_cancellable(true);
            if self.state().offline_prepared {
                self.keep_offline.store(true, Ordering::Relaxed);
                return Ok(());
            }
            let prepared = offline.update_prepared().await.map_err(pk::call_error)?;
            attempts -= 1;
            // New package lists can arrive between the two steps. The
            // downloads remain, so a second attempt is quick.
            if prepared || attempts == 0 {
                result.map_err(pk::call_error)?;
                return Err(Error::Failed(
                    "PackageKit did not keep the prepared updates".into(),
                ));
            }
        }
    }

    async fn cancel_offline(&self) -> Result<()> {
        if !self.state().available {
            return Err(Error::NotAvailable("PackageKit is not available".into()));
        }
        if !self.jobs.list().is_empty() {
            return Err(Error::Busy("a job is running, cancel it first".into()));
        }
        let offline = self.offline_proxy().await?;
        offline.cancel().await.map_err(pk::call_error)?;
        self.keep_offline.store(false, Ordering::Relaxed);
        self.refresh_offline().await
    }

    /// Runs a transaction that reports to `job`.
    async fn transact(
        &self,
        job: &mut Job,
        request: Request<'_>,
        interactive: bool,
        cancel: &CancellationToken,
    ) -> Result<Outcome> {
        self.set_cancellable(false);
        let mut report = |progress: Progress| {
            self.set_cancellable(progress.cancellable());
            job.progress(
                pk::fraction(progress.percentage),
                pk::stage(progress.status),
            );
        };
        let system = &self.context.system;
        let result = transaction::run(system, request, interactive, cancel, &mut report).await;
        self.set_cancellable(true);
        result
    }
}

fn cancelled() -> Error {
    Error::Cancelled("the job was cancelled".into())
}

/// When the lists were refreshed, as Unix time. PackageKit answers with the
/// largest number if it never did that.
fn last_checked(elapsed: u32, now: SystemTime) -> i64 {
    if elapsed == u32::MAX {
        return 0;
    }
    let now = now.duration_since(UNIX_EPOCH).unwrap_or_default().as_secs();
    i64::try_from(now.saturating_sub(elapsed.into())).unwrap_or(0)
}

/// Corrects the kind of security updates. Without apt-cache the kinds of
/// PackageKit remain.
async fn mark_security(apt_cache: &Path, updates: &mut [Update]) {
    let hidden = |update: &&Update| !matches!(update.kind, "security" | "blocked");
    let candidates: Vec<_> = updates
        .iter()
        .filter(hidden)
        .map(Update::candidate)
        .collect();
    let security: Vec<bool> = match apt::security_updates(apt_cache, &candidates).await {
        Ok(found) => updates
            .iter()
            .map(|update| found.contains(&update.candidate()))
            .collect(),
        Err(error) => {
            tracing::warn!(%error, "cannot tell which updates fix security problems");
            return;
        }
    };
    for (update, security) in updates.iter_mut().zip(security) {
        if security {
            update.kind = "security";
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn lists_updates_only() {
        let package = |info, id: &str| Package {
            info,
            id: id.to_owned(),
            summary: "Text".to_owned(),
        };
        let updates = updates_from(vec![
            package(6, "tar;1.35-2;amd64;ubuntu-resolute-updates-main"),
            package(27, "new-dependency;1;all;x"),
            package(9, "apt;3.2;amd64;x"),
            package(6, "tar;1.35-2;amd64;ubuntu-resolute-updates-main"),
        ]);
        let kinds: Vec<_> = updates.iter().map(|u| (u.part(0), u.kind)).collect();
        assert_eq!(kinds, [("apt", "blocked"), ("tar", "bugfix")]);
        assert_eq!(updates[1].part(2), "amd64");
        assert_eq!(updates[1].to_dict().len(), 6);
    }

    #[test]
    fn restores_ever_more_slowly() {
        let start = Instant::now();
        let mut restores = Backoff::default();
        assert_eq!(restores.delay(start), Duration::ZERO);
        restores.started(start);
        assert_eq!(restores.delay(start), Duration::from_secs(60));
        restores.started(start);
        assert_eq!(restores.delay(start), Duration::from_secs(120));
        for _ in 0..50 {
            restores.started(start);
        }
        assert_eq!(restores.delay(start), Backoff::LONGEST);
        let later = start + 3 * Backoff::LONGEST;
        assert_eq!(restores.delay(later), Duration::ZERO);
        restores.started(later);
        assert_eq!(restores.delay(later), Duration::from_secs(60));
    }

    #[test]
    fn computes_the_last_check() {
        let now = UNIX_EPOCH + Duration::from_secs(1_000_000);
        assert_eq!(last_checked(u32::MAX, now), 0);
        assert_eq!(last_checked(400, now), 999_600);
        assert_eq!(last_checked(2_000_000, now), 0);
    }
}
