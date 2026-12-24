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
use crate::wish::Wish;
use crate::{Options, PATH, reboot};

/// How often a list that could not be read is tried again.
const RETRIES: u32 = 3;
/// The longest pause before the next attempt to start PackageKit.
const LONGEST_RETRY: Duration = Duration::from_secs(300);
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
        part(&self.id, index)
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

/// A part of a package ID.
fn part(id: &str, index: usize) -> &str {
    id.split(';').nth(index).unwrap_or_default()
}

fn candidate(id: &str) -> Candidate<'_> {
    Candidate {
        name: part(id, 0),
        version: part(id, 1),
        architecture: part(id, 2),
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
#[derive(Debug)]
struct Backoff {
    /// The first pause. Each repetition doubles it.
    first: Duration,
    last: Option<Instant>,
    repeats: u32,
    /// A task already waits for the next attempt.
    waiting: bool,
}

impl Backoff {
    const LONGEST: Duration = Duration::from_secs(3600);

    fn new(first: Duration) -> Self {
        Self {
            first,
            last: None,
            repeats: 0,
            waiting: false,
        }
    }

    fn pause(&self) -> Duration {
        doubled(self.first, self.repeats, Self::LONGEST)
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

/// `first`, doubled `times` times, but at most `longest`.
fn doubled(first: Duration, times: u32, longest: Duration) -> Duration {
    first
        .saturating_mul(2u32.saturating_pow(times))
        .min(longest)
}

struct Service {
    context: Context,
    options: Options,
    jobs: Jobs,
    state: Mutex<State>,
    /// Held while PackageKit works for us, so that lists are not read
    /// in the middle of an installation.
    working: tokio::sync::Mutex<()>,
    /// Orders the reads of the offline state. Holds whether updates were ready
    /// for the restart at the last one, `None` before the first.
    offline: tokio::sync::Mutex<Option<bool>>,
    /// The user wants the updates to install during the next restart.
    wish: Wish,
    /// `CancelOffline` runs, maybe with an open password dialog.
    cancelling_offline: AtomicBool,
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
        self.service.jobs.list()
    }

    #[zbus(out_args("job"))]
    async fn check(&self) -> Result<String> {
        self.service.check().await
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
        self.service.jobs.cancel(&job)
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
    let wish = Wish::load(options.state_folder.as_deref(), &options.offline_results);
    let restores = Mutex::new(Backoff::new(options.restore_delay));
    let service = Arc::new(Service {
        context: context.clone(),
        options,
        jobs,
        state: Mutex::default(),
        working: tokio::sync::Mutex::default(),
        offline: tokio::sync::Mutex::default(),
        wish,
        cancelling_offline: AtomicBool::new(false),
        restores,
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
                self.set_unavailable().await;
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

    /// Forgets everything that came from PackageKit.
    async fn set_unavailable(&self) {
        self.apply(|state| {
            *state = State {
                reboot_required: state.reboot_required,
                ..State::default()
            }
        })
        .await;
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
        let mut failures: u32 = 0;
        let mut retry: Option<Duration> = None;
        loop {
            tokio::select! {
                () = self.reload.notified() => {}
                () = tokio::time::sleep(retry.unwrap_or_default()), if retry.is_some() => {}
            }
            retry = None;
            let _working = self.working.lock().await;
            match self.load(&CancellationToken::new()).await {
                Ok(()) => {
                    failures = 0;
                    self.restore_if_lost();
                }
                Err(Error::NotAvailable(reason)) if self.can_start().await => {
                    // A crash, or a start that failed. One of them is no
                    // reason to show an empty list. No signal tells when the
                    // next start would work, so try again now and then.
                    tracing::warn!(reason, "PackageKit did not answer");
                    if failures > 0 {
                        self.set_unavailable().await;
                    }
                    let first = self.options.retry_delay;
                    retry = Some(doubled(first, failures, LONGEST_RETRY));
                    failures = failures.saturating_add(1);
                }
                Err(Error::NotAvailable(reason)) => {
                    // Its arrival on the bus causes the next look.
                    failures = 0;
                    tracing::info!(reason, "PackageKit is not available");
                    self.set_unavailable().await;
                }
                Err(error) => {
                    failures = failures.saturating_add(1);
                    retry = (failures <= RETRIES).then_some(self.options.retry_delay);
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
        let mut last = self.offline.lock().await;
        let proxy = self.offline_proxy().await?;
        let prepared = proxy.update_prepared().await.map_err(pk::call_error)?;
        let triggered = proxy.update_triggered().await.map_err(pk::call_error)?;
        let ready = prepared && triggered;
        if ready {
            // Another program can have prepared it. During `CancelOffline`
            // this is only the state that is about to end.
            if !self.cancelling_offline.load(Ordering::SeqCst) {
                self.wish.set(true);
            }
        } else if prepared && *last != Some(false) {
            // It was ready and only the trigger is gone: someone has cancelled
            // it. If the preparation itself is gone, new package lists have
            // undone it, and the wish remains. It also remains if this service
            // has downloaded the updates but could not trigger them yet.
            self.wish.set(false);
        }
        *last = Some(ready);
        self.apply(|state| state.offline_prepared = ready).await;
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

    async fn report_jobs(self: Arc<Self>, mut events: mpsc::UnboundedReceiver<Event>) {
        while let Some(event) = events.recv().await {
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

    /// Works even while `Available` is false, if the bus can start PackageKit.
    async fn check(self: &Arc<Self>) -> Result<String> {
        if !self.state().available && !self.can_start().await {
            return Err(unavailable());
        }
        self.start_job(Work::Check)
    }

    fn begin(self: &Arc<Self>, work: Work) -> Result<String> {
        if !self.state().available {
            return Err(unavailable());
        }
        self.start_job(work)
    }

    fn start_job(self: &Arc<Self>, work: Work) -> Result<String> {
        let job = self.jobs.start_exclusive(work.kind(), true)?;
        let id = job.id().to_owned();
        tokio::spawn(self.clone().perform(job, work));
        Ok(id)
    }

    fn restores(&self) -> MutexGuard<'_, Backoff> {
        self.restores.lock().unwrap_or_else(PoisonError::into_inner)
    }

    /// Prepares the offline update again if new package lists have undone it.
    fn restore_if_lost(self: &Arc<Self>) {
        let state = self.state().clone();
        if !self.wish.get() || state.offline_prepared || !state.available {
            return;
        }
        let mut restores = self.restores();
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
                service.restores().waiting = false;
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
                if lost && self.wish.get() {
                    // The lists are new, which is what the caller asked for.
                    if let Err(error) = self.prepare(job, false, cancel).await {
                        // The next attempt has to wait.
                        self.restores().started(Instant::now());
                        self.restore_failed(&error);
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
                self.refresh_reboot().await;
                self.verify_installed(&package_ids).await?;
                self.wish.set(false);
                Ok(())
            }
            Work::PrepareOffline => self.prepare(job, true, cancel).await,
            Work::RestoreOffline => {
                let result = self.prepare(job, false, cancel).await;
                if let Err(error) = &result {
                    self.restore_failed(error);
                }
                match result {
                    // Another program has installed them in the meantime.
                    Err(Error::NotFound(_)) => Ok(()),
                    result => result,
                }
            }
        }
    }

    /// The apt backend reports some of its failures as success. So a requested
    /// package that is still listed as an update was not installed.
    async fn verify_installed(&self, package_ids: &[String]) -> Result<()> {
        if let Err(error) = self.load(&CancellationToken::new()).await {
            self.reload.notify_one();
            return Err(Error::Failed(format!(
                "cannot find out whether the updates are installed: {}",
                error.message()
            )));
        }
        let state = self.state();
        let left: Vec<_> = state
            .updates
            .iter()
            .filter(|update| package_ids.contains(&update.id))
            .map(|update| update.part(0))
            .collect();
        if left.is_empty() {
            return Ok(());
        }
        Err(Error::Failed(format!(
            "PackageKit reported success but did not install {}",
            left.join(", ")
        )))
    }

    /// Gives up the offline update if another attempt cannot help. After other
    /// errors, such as a missing network, `restore_if_lost` tries again.
    fn restore_failed(&self, error: &Error) {
        let hopeless = matches!(
            error,
            Error::NotFound(_) | Error::Cancelled(_) | Error::NotAuthorized(_)
        ) || pk::is_untrusted(error);
        if hopeless {
            tracing::warn!(%error, "the updates are no longer prepared for the next restart");
            self.wish.set(false);
        } else {
            tracing::warn!(%error, "cannot prepare the updates again yet");
        }
    }

    /// Fails unless apt has every archive for the installation. Without them
    /// the next restart would install nothing.
    async fn verify_downloads(&self, package_ids: &[String]) -> Result<()> {
        let daemon = PackageKitProxy::builder(&self.context.system)
            .cache_properties(CacheProperties::No)
            .build()
            .await?;
        if daemon.backend_name().await.map_err(pk::call_error)? != "apt" {
            return Ok(());
        }
        let candidates: Vec<_> = package_ids.iter().map(|id| candidate(id)).collect();
        let missing = apt::missing_archives(&self.options.apt_get, &candidates).await?;
        match missing.first() {
            None => Ok(()),
            Some(first) => Err(Error::Failed(format!(
                "PackageKit reported success but did not download {} archives, such as {first}",
                missing.len()
            ))),
        }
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
            job.progress(-1.0, "finishing");
            tokio::select! {
                verified = self.verify_downloads(&package_ids) => verified?,
                () = cancel.cancelled() => return Err(cancelled()),
            }
            job.set_cancellable(false);
            if cancel.is_cancelled() {
                return Err(cancelled());
            }
            // `CancelOffline` can have come since this started by itself.
            if !interactive && !self.wish.get() {
                return Err(cancelled());
            }
            let offline = self.offline_proxy().await?;
            let result = if interactive {
                offline.trigger("reboot").await
            } else {
                offline.trigger_quietly("reboot").await
            };
            self.refresh_offline().await?;
            job.set_cancellable(true);
            if self.state().offline_prepared {
                self.wish.set(true);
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

    async fn cancel_offline(self: &Arc<Self>) -> Result<()> {
        if !self.state().available {
            return Err(unavailable());
        }
        if !self.jobs.list().is_empty() {
            return Err(Error::Busy("a job is running, cancel it first".into()));
        }
        if self.cancelling_offline.swap(true, Ordering::SeqCst) {
            return Err(Error::Busy("this is being cancelled already".into()));
        }
        // The wish goes first. A password dialog can stay open for long, and a
        // job that prepares the updates again must not start behind it.
        let wished = self.wish.set(false);
        let cancelled = async {
            let offline = self.offline_proxy().await?;
            offline.cancel().await.map_err(pk::call_error)
        }
        .await;
        let result = match cancelled {
            Ok(()) => self.refresh_offline().await,
            Err(error) => {
                if wished {
                    self.wish.set(true);
                }
                Err(error)
            }
        };
        self.cancelling_offline.store(false, Ordering::SeqCst);
        // The updates can have been lost in the meantime.
        self.restore_if_lost();
        result
    }

    /// Runs a transaction that reports to `job`.
    async fn transact(
        &self,
        job: &mut Job,
        request: Request<'_>,
        interactive: bool,
        cancel: &CancellationToken,
    ) -> Result<Outcome> {
        job.set_cancellable(false);
        let mut report = |progress: Progress| {
            job.set_cancellable(progress.cancellable());
            job.progress(
                pk::fraction(progress.percentage),
                pk::stage(progress.status),
            );
        };
        let system = &self.context.system;
        let result = transaction::run(system, request, interactive, cancel, &mut report).await;
        job.set_cancellable(true);
        result
    }
}

fn unavailable() -> Error {
    Error::NotAvailable("PackageKit is not available".into())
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
        .map(|update| candidate(&update.id))
        .collect();
    let security: Vec<bool> = match apt::security_updates(apt_cache, &candidates).await {
        Ok(found) => updates
            .iter()
            .map(|update| found.contains(&candidate(&update.id)))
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
        let mut restores = Backoff::new(Duration::from_secs(60));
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
