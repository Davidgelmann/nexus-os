//! The D-Bus object, its state and its jobs.

use std::path::Path;
use std::rc::Rc;
use std::sync::{Arc, Mutex, MutexGuard, PoisonError};
use std::time::Duration;

use libflatpak::gio::{self, prelude::CancellableExt};
use nexus_core::bus::ROOT_PATH;
use nexus_core::jobs::{Event, Job, Jobs, finished_arguments};
use nexus_core::{Context, Dict, Error, Result, dict};
use tokio::sync::{Notify, Semaphore, mpsc};
use tokio_util::sync::CancellationToken;
use zbus::object_server::{InterfaceRef, SignalEmitter};

use crate::appstream::{Component, Languages};
use crate::catalogue::{self, Catalogue, Offer};
use crate::installation::{self, InstalledInfo, Snapshot};
use crate::monitor::Monitor;
use crate::refs::{self, Kind, Reference};
use crate::transaction::{self, Change, Gate, Report, UpdateInfo};
use crate::{Options, thread, user_data};

/// Jobs run one after the other, because Flatpak locks the installation. More
/// waiting ones than this are a mistake of the client.
const MAX_JOBS: usize = 64;
const MAX_RESULTS: u32 = 500;
const MAX_TEXT: usize = 256;
/// Flatpak reports each ref of a transaction. One update of the state is enough.
const SETTLE: Duration = Duration::from_millis(300);
/// libflatpak does not notice a cancellation while a server is silent. After
/// this time the job ends anyway, unless it is changing the installation.
const GRACE: Duration = Duration::from_secs(2);
const RETRY: Duration = Duration::from_secs(60);

#[derive(Debug)]
struct Service {
    options: Options,
    snapshot: Mutex<Snapshot>,
    updates: Mutex<Vec<UpdateInfo>>,
    catalogue: Arc<Mutex<Catalogue>>,
    jobs: Jobs,
    /// Held by the job that runs.
    turn: Arc<Semaphore>,
    /// Held from the reading of the state until it is stored, and for each other
    /// change of `updates`, so that an old state never replaces a new one.
    reload: tokio::sync::Mutex<()>,
}

/// What the work of a job needs.
struct Task<'a> {
    options: &'a Options,
    cancellable: &'a gio::Cancellable,
    gate: &'a Arc<Gate>,
    report: &'a Report,
}

/// What a job leaves behind besides its result.
#[derive(Debug)]
enum Outcome {
    Nothing,
    /// The complete list of updates.
    Updates(Vec<UpdateInfo>),
    /// These are up to date now.
    Updated(Change),
}

fn lock<T>(mutex: &Mutex<T>) -> MutexGuard<'_, T> {
    mutex.lock().unwrap_or_else(PoisonError::into_inner)
}

pub async fn start(context: &Context, options: Options) -> Result<()> {
    let (jobs, events) = Jobs::new();
    let service = Arc::new(Service {
        catalogue: Arc::new(Mutex::new(Catalogue::new(Languages::new(
            &options.languages,
        )))),
        options,
        snapshot: Mutex::default(),
        updates: Mutex::default(),
        jobs,
        turn: Arc::new(Semaphore::new(1)),
        reload: tokio::sync::Mutex::default(),
    });
    let path = format!("{ROOT_PATH}/Flatpak");
    let server = context.session.object_server();
    let object = Flatpak {
        service: service.clone(),
        interface: Arc::default(),
    };
    let slot = object.interface.clone();
    server.at(path.as_str(), object).await?;
    let interface: Interface = server.interface(path.as_str()).await?;
    // Methods that change the state need it to announce that.
    let _ = slot.set(interface.clone());
    tokio::spawn(forward(events, interface.clone()));
    tokio::spawn(watch(service, interface));
    Ok(())
}

type Interface = InterfaceRef<Flatpak>;

/// Sends the signals of the jobs.
async fn forward(mut events: mpsc::UnboundedReceiver<Event>, interface: Interface) {
    let emitter = interface.signal_emitter();
    while let Some(event) = events.recv().await {
        let sent = match event {
            Event::ListChanged => interface.get().await.jobs_changed(emitter).await,
            Event::Progress {
                job,
                fraction,
                stage,
            } => Flatpak::job_progress(emitter, &job, fraction, &stage).await,
            Event::Finished { job, result } => {
                let (success, error, message) = finished_arguments(&result);
                Flatpak::job_finished(emitter, &job, success, &error, &message).await
            }
        };
        if let Err(error) = sent {
            tracing::warn!(%error, "cannot send a signal");
        }
    }
}

/// Reads the state again whenever another program changes the installation.
async fn watch(service: Arc<Service>, interface: Interface) {
    let changed = Arc::new(Notify::new());
    let path = service.options.location.path();
    // Starts before the first reading, so that no change falls in between.
    let _monitor = loop {
        match Monitor::start(&path, changed.clone()).await {
            Ok(monitor) => break monitor,
            Err(error) => {
                tracing::error!(%error, "cannot watch the Flatpak installation");
                service.reload(&interface).await;
                // Only happens without inotify instances left.
                tokio::time::sleep(RETRY).await;
            }
        }
    };
    loop {
        service.reload(&interface).await;
        changed.notified().await;
        tokio::time::sleep(SETTLE).await;
    }
}

/// Ends when the job was cancelled, does not react and can be given up.
async fn given_up(token: &CancellationToken, gate: &Gate) {
    token.cancelled().await;
    tokio::time::sleep(GRACE).await;
    if !gate.give_up() {
        std::future::pending::<()>().await;
    }
}

impl Service {
    /// Reads the installation and announces what is different.
    async fn reload(&self, interface: &Interface) {
        let _guard = self.reload.lock().await;
        let location = self.options.location.clone();
        let read = thread::run("flatpak-read", move || Snapshot::read(&location)).await;
        let snapshot = match read.and_then(|snapshot| snapshot) {
            Ok(snapshot) => snapshot,
            Err(error) => {
                tracing::warn!(%error, "Flatpak is not available");
                Snapshot::default()
            }
        };
        // Somebody else may have installed or removed something meanwhile.
        let updates_changed = self.edit_updates(|updates| {
            updates.retain(|update| {
                snapshot
                    .installed(&update.reference)
                    .is_some_and(|installed| installed.commit != update.commit)
            });
        });
        let old = std::mem::replace(&mut *lock(&self.snapshot), snapshot.clone());

        let emitter = interface.signal_emitter();
        let object = interface.get().await;
        let mut sent = Vec::new();
        if old.remotes != snapshot.remotes {
            sent.push(object.remotes_changed(emitter).await);
        }
        if old.installed != snapshot.installed {
            sent.push(object.installed_changed(emitter).await);
        }
        if updates_changed {
            sent.push(object.updates_changed(emitter).await);
        }
        // Last, so that the lists are there when a client sees this.
        if old.available != snapshot.available {
            sent.push(object.available_changed(emitter).await);
        }
        for error in sent.into_iter().filter_map(zbus::Result::err) {
            tracing::warn!(%error, "cannot announce a change");
        }
    }

    /// Says whether `edit` made a difference. The caller holds `reload`.
    fn edit_updates(&self, edit: impl FnOnce(&mut Vec<UpdateInfo>)) -> bool {
        let mut updates = lock(&self.updates);
        let old = updates.clone();
        edit(&mut updates);
        *updates != old
    }

    async fn change_updates(
        &self,
        interface: &Interface,
        edit: impl FnOnce(&mut Vec<UpdateInfo>) + Send,
    ) {
        // Without this, a reload that began earlier would judge the new list by
        // an old state of the installation.
        let _guard = self.reload.lock().await;
        if self.edit_updates(edit) {
            let object = interface.get().await;
            if let Err(error) = object.updates_changed(interface.signal_emitter()).await {
                tracing::warn!(%error, "cannot announce a change");
            }
        }
    }

    fn snapshot(&self) -> Snapshot {
        lock(&self.snapshot).clone()
    }

    /// Starts `work` on a thread of its own once no other job runs. Gives the ID
    /// at once.
    fn spawn_job<W>(self: &Arc<Self>, interface: &Interface, kind: &str, work: W) -> Result<String>
    where
        W: FnOnce(&Task<'_>) -> (Outcome, Result<()>) + Send + 'static,
    {
        if self.jobs.list().len() >= MAX_JOBS {
            return Err(Error::Busy("too many jobs are waiting".into()));
        }
        let job = self.jobs.start(kind, true);
        let id = job.id().to_owned();
        let service = self.clone();
        let interface = interface.clone();
        tokio::spawn(async move { service.run_job(&interface, job, work).await });
        Ok(id)
    }

    async fn run_job<W>(&self, interface: &Interface, mut job: Job, work: W)
    where
        W: FnOnce(&Task<'_>) -> (Outcome, Result<()>) + Send + 'static,
    {
        let token = job.cancel_token();
        if self.turn.available_permits() == 0 {
            job.progress(-1.0, "waiting");
        }
        let _turn = tokio::select! {
            biased;
            () = token.cancelled() => {
                job.finish(Err(Error::Cancelled("the job was cancelled".into())));
                return;
            }
            turn = self.turn.acquire() => turn,
        };
        let cancellable = gio::Cancellable::new();
        let canceller = tokio::spawn({
            let (token, cancellable) = (token.clone(), cancellable.clone());
            async move {
                token.cancelled().await;
                cancellable.cancel();
            }
        });
        let gate = Arc::new(Gate::default());
        // The thread reports progress, and this function may finish the job early.
        let job = Arc::new(Mutex::new(Some(job)));
        let done = thread::run("flatpak-job", {
            let (options, gate, job) = (self.options.clone(), gate.clone(), job.clone());
            move || {
                let report: Report = Rc::new(move |fraction, stage| {
                    if let Some(job) = lock(&job).as_mut() {
                        job.progress(fraction, stage);
                    }
                });
                work(&Task {
                    options: &options,
                    cancellable: &cancellable,
                    gate: &gate,
                    report: &report,
                })
            }
        });
        tokio::pin!(done);
        let done = tokio::select! {
            done = &mut done => done,
            () = given_up(&token, &gate) => {
                if let Some(job) = lock(&job).take() {
                    job.finish(Err(Error::Cancelled("the job was cancelled".into())));
                }
                // The next job still has to wait for the thread.
                done.await
            }
        };
        canceller.abort();
        let (outcome, result) = done.unwrap_or_else(|error| (Outcome::Nothing, Err(error)));
        match outcome {
            Outcome::Nothing => {}
            Outcome::Updates(found) => {
                self.change_updates(interface, |updates| *updates = found)
                    .await;
            }
            Outcome::Updated(change) => {
                self.change_updates(interface, |updates| match &change {
                    Change::Update { references } => {
                        updates.retain(|update| !references.contains(&update.reference));
                    }
                    Change::UpdateAll => updates.clear(),
                    Change::Install { .. } | Change::Uninstall { .. } => {}
                })
                .await;
            }
        }
        // A client that hears of the end then finds the new state.
        self.reload(interface).await;
        if let Some(job) = lock(&job).take() {
            job.finish(result);
        }
    }

    /// Runs a query on the catalogue without blocking D-Bus.
    async fn with_catalogue<T: Send + 'static>(
        &self,
        query: impl FnOnce(&[Arc<Vec<Offer>>], &Snapshot) -> T + Send + 'static,
    ) -> Result<T> {
        let snapshot = self.snapshot();
        let catalogue = self.catalogue.clone();
        thread::run("flatpak-search", move || {
            let offers = lock(&catalogue).offers(&snapshot.sources());
            query(&offers, &snapshot)
        })
        .await
    }
}

/// `io.github.davidgelmann.Nexus1.Flatpak`
struct Flatpak {
    service: Arc<Service>,
    /// Set right after the object is on the bus.
    interface: Arc<std::sync::OnceLock<Interface>>,
}

impl Flatpak {
    fn interface(&self) -> Result<Interface> {
        self.interface
            .get()
            .cloned()
            .ok_or_else(|| Error::NotAvailable("the service is still starting".into()))
    }

    /// Fails unless Flatpak can be used. Looks again before it gives up, because
    /// not every repair of the installation is noticed.
    async fn check_available(&self) -> Result<Interface> {
        let interface = self.interface()?;
        if !self.service.snapshot().available {
            self.service.reload(&interface).await;
        }
        if self.service.snapshot().available {
            Ok(interface)
        } else {
            Err(Error::NotAvailable(
                "the Flatpak installation cannot be opened".into(),
            ))
        }
    }

    /// Like [`Self::check_available`], with a state that is surely current.
    async fn fresh_snapshot(&self) -> Result<(Interface, Snapshot)> {
        let interface = self.interface()?;
        self.service.reload(&interface).await;
        let interface = self.check_available().await?;
        Ok((interface, self.service.snapshot()))
    }
}

#[zbus::interface(name = "io.github.davidgelmann.Nexus1.Flatpak")]
impl Flatpak {
    #[zbus(property)]
    fn available(&self) -> bool {
        lock(&self.service.snapshot).available
    }

    #[zbus(property)]
    fn remotes(&self) -> Vec<Dict> {
        let snapshot = lock(&self.service.snapshot);
        snapshot
            .remotes
            .iter()
            .map(|remote| remote.dict())
            .collect()
    }

    #[zbus(property)]
    fn installed(&self) -> Vec<Dict> {
        let snapshot = lock(&self.service.snapshot);
        snapshot.installed.iter().map(InstalledInfo::dict).collect()
    }

    #[zbus(property)]
    fn updates(&self) -> Vec<Dict> {
        let updates = lock(&self.service.updates);
        updates.iter().map(UpdateInfo::dict).collect()
    }

    #[zbus(property)]
    fn jobs(&self) -> Vec<Dict> {
        self.service.jobs.list()
    }

    async fn refresh(&self) -> Result<String> {
        let interface = self.check_available().await?;
        self.service
            .spawn_job(&interface, "refresh", |task| match refresh(task) {
                Ok((updates, result)) => (Outcome::Updates(updates), result),
                Err(error) => (Outcome::Nothing, Err(error)),
            })
    }

    async fn enable_flathub(&self) -> Result<()> {
        let interface = self.check_available().await?;
        let location = self.service.options.location.clone();
        let result = thread::run("flatpak-remote", move || {
            installation::enable_flathub(&location)
        })
        .await?;
        self.service.reload(&interface).await;
        result
    }

    async fn search(&self, text: String, limit: u32) -> Result<Vec<Dict>> {
        if text.chars().count() > MAX_TEXT {
            return Err(Error::InvalidArgument("the search text is too long".into()));
        }
        self.check_available().await?;
        let limit = usize::try_from(limit.min(MAX_RESULTS)).unwrap_or_default();
        self.service
            .with_catalogue(move |offers, snapshot| {
                catalogue::search(offers, &text, limit)
                    .into_iter()
                    .map(|offer| offer_dict(offer, snapshot))
                    .collect()
            })
            .await
    }

    async fn details(&self, id: String) -> Result<Dict> {
        refs::check_id(&id)?;
        self.check_available().await?;
        let options = self.service.options.clone();
        self.service
            .with_catalogue(move |offers, snapshot| details(&options, offers, snapshot, &id))
            .await?
    }

    async fn install(&self, remote: String, r#ref: String) -> Result<String> {
        refs::check_remote(&remote)?;
        Reference::parse(&r#ref)?;
        let (interface, snapshot) = self.fresh_snapshot().await?;
        let known = snapshot
            .remotes
            .iter()
            .find(|known| known.name == remote)
            .ok_or_else(|| Error::NotFound(format!("there is no remote {remote}")))?;
        if !known.enabled {
            return Err(Error::InvalidArgument(format!(
                "the remote {remote} is disabled"
            )));
        }
        if snapshot.installed(&r#ref).is_some() {
            return Err(Error::InvalidArgument(format!(
                "{} is already installed",
                r#ref
            )));
        }
        let change = Change::Install {
            remote,
            reference: r#ref,
        };
        self.service.spawn_job(&interface, "install", move |task| {
            let result = apply(task, &change);
            (Outcome::Nothing, result)
        })
    }

    async fn uninstall(&self, r#ref: String, delete_data: bool) -> Result<String> {
        let id = {
            let reference = Reference::parse(&r#ref)?;
            if delete_data && reference.kind != Kind::App {
                return Err(Error::InvalidArgument(
                    "only applications have personal data".into(),
                ));
            }
            reference.id.to_owned()
        };
        let (interface, snapshot) = self.fresh_snapshot().await?;
        if snapshot.installed(&r#ref).is_none() {
            return Err(Error::NotFound(format!("{} is not installed", r#ref)));
        }
        let service = &self.service;
        service.spawn_job(&interface, "uninstall", move |task| {
            let result = uninstall(task, &r#ref, &id, delete_data);
            (Outcome::Nothing, result)
        })
    }

    async fn update(&self, refs: Vec<String>) -> Result<String> {
        for reference in &refs {
            Reference::parse(reference)?;
        }
        let (interface, snapshot) = self.fresh_snapshot().await?;
        if let Some(missing) = refs
            .iter()
            .find(|reference| snapshot.installed(reference).is_none())
        {
            return Err(Error::NotFound(format!("{missing} is not installed")));
        }
        let change = if refs.is_empty() {
            Change::UpdateAll
        } else {
            Change::Update { references: refs }
        };
        self.service.spawn_job(&interface, "update", move |task| {
            match apply(task, &change) {
                Ok(()) => (Outcome::Updated(change), Ok(())),
                // What did get updated drops out by its commit.
                Err(error) => (Outcome::Nothing, Err(error)),
            }
        })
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

fn apply(task: &Task<'_>, change: &Change) -> Result<()> {
    let installation = task.options.location.open()?;
    transaction::change(
        &installation,
        change,
        task.cancellable,
        task.gate,
        task.report,
    )
}

/// Fails as a whole only if there is no list of updates.
fn refresh(task: &Task<'_>) -> Result<(Vec<UpdateInfo>, Result<()>)> {
    let installation = task.options.location.open()?;
    let fetched = transaction::fetch_catalogues(&installation, task.cancellable, task.report);
    if let Err(error @ Error::Cancelled(_)) = fetched {
        return Err(error);
    }
    let (updates, found) = transaction::find_updates(&installation, task.cancellable)?;
    // Both usually fail for the same reason.
    Ok((updates, fetched.and(found)))
}

fn uninstall(task: &Task<'_>, reference: &str, id: &str, delete_data: bool) -> Result<()> {
    if delete_data {
        // Checked before anything is removed, and only now, because the job may
        // have waited for its turn.
        check_data_is_unused(task.options, reference, id)?;
        user_data::check(&task.options.home, id)?;
    }
    let change = Change::Uninstall {
        reference: reference.to_owned(),
    };
    apply(task, &change)?;
    if delete_data {
        remove_data(task.cancellable, task.report, &task.options.home, id)?;
    }
    Ok(())
}

/// The second half of an uninstallation. Somebody who cancelled during the first
/// half still keeps the data.
fn remove_data(
    cancellable: &gio::Cancellable,
    report: &Report,
    home: &Path,
    id: &str,
) -> Result<()> {
    if cancellable.is_cancelled() {
        return Err(Error::Cancelled(format!(
            "{id} is removed, but its data is kept"
        )));
    }
    report(1.0, "deleting data");
    user_data::remove(home, id).map_err(|error| {
        Error::Failed(format!(
            "{id} is removed, but its data is not: {}",
            error.message()
        ))
    })
}

/// All branches of an application, in all installations, use the same data.
fn check_data_is_unused(options: &Options, reference: &str, id: &str) -> Result<()> {
    if installation::is_running(id) {
        return Err(Error::Busy(format!("{id} is running")));
    }
    let used = |by: &str| Err(Error::Busy(format!("{by} still uses the data of {id}")));
    let snapshot = Snapshot::read(&options.location)?;
    let other = snapshot
        .installed
        .iter()
        .find(|other| other.is_app && other.id == id && other.reference != reference);
    if let Some(other) = other {
        return used(&other.reference);
    }
    let personal = options.personal_installation.join("app").join(id);
    if personal.try_exists()? {
        return used(&format!("the copy in {}", personal.display()));
    }
    match installation::other_system_installation_with(&options.location, id)? {
        Some(path) => used(&format!("the copy in {}", path.display())),
        None => Ok(()),
    }
}

fn offer_dict(offer: &Offer, snapshot: &Snapshot) -> Dict {
    let installed = snapshot
        .installed
        .iter()
        .any(|installed| installed.is(offer));
    search_dict(
        &offer.id,
        &offer.component,
        &offer.remote,
        &offer.icon(),
        installed,
    )
}

fn search_dict(id: &str, component: &Component, remote: &str, icon: &str, installed: bool) -> Dict {
    let name = if component.name.is_empty() {
        id
    } else {
        component.name.as_str()
    };
    dict! {
        "id" => id,
        "ref" => component.reference.as_str(),
        "remote" => remote,
        "name" => name,
        "summary" => component.summary.as_str(),
        "icon" => icon,
        "installed" => installed,
    }
}

fn details(
    options: &Options,
    offers: &[Arc<Vec<Offer>>],
    snapshot: &Snapshot,
    id: &str,
) -> Result<Dict> {
    let is_installed = |offer: &Offer| snapshot.installed.iter().any(|app| app.is(offer));
    let missing = match catalogue::find(offers, id, is_installed) {
        Ok(offer) => {
            let mut details = offer_dict(offer, snapshot);
            details.extend(more_details(&offer.component));
            return Ok(details);
        }
        Err(error) => error,
    };
    // Installed applications bring their own data, which also works offline and
    // for those that came from a file.
    let installed = snapshot
        .installed
        .iter()
        .find(|installed| installed.is_app && installed.id == id)
        .ok_or(missing)?;
    let component = own_component(options, installed);
    let mut details = search_dict(id, &component, &installed.remote, &installed.icon, true);
    details.extend(more_details(&component));
    Ok(details)
}

fn more_details(component: &Component) -> Dict {
    dict! {
        "description" => component.description.as_str(),
        "developer" => component.developer.as_str(),
        "license" => component.license.as_str(),
        "homepage" => component.homepage.as_str(),
        "screenshots" => component.screenshots.clone(),
        "version" => component.version.as_str(),
    }
}

fn own_component(options: &Options, installed: &InstalledInfo) -> Component {
    let languages = Languages::new(&options.languages);
    let own = installation::installed_appdata(&options.location, installed)
        .and_then(|data| catalogue::parse_packed(&data[..], &languages))
        .map(|components| components.into_iter().next());
    let mut component = match own {
        Ok(component) => component.unwrap_or_default(),
        Err(error) => {
            tracing::info!(id = installed.id, %error, "the application has no own details");
            Component::default()
        }
    };
    // Flatpak knows these even if the data is missing.
    component.reference.clone_from(&installed.reference);
    for (value, known) in [
        (&mut component.name, &installed.name),
        (&mut component.summary, &installed.summary),
        (&mut component.version, &installed.version),
        (&mut component.license, &installed.license),
    ] {
        if value.is_empty() {
            value.clone_from(known);
        }
    }
    component
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_cancellation_keeps_the_data() {
        let home = tempfile::tempdir().unwrap();
        let data = home.path().join(".var/app/org.example.App");
        std::fs::create_dir_all(&data).unwrap();
        let report: Report = Rc::new(|_, _| {});
        let remove = |cancellable: &gio::Cancellable| {
            remove_data(cancellable, &report, home.path(), "org.example.App")
        };
        let cancelled = gio::Cancellable::new();
        cancelled.cancel();
        assert!(matches!(remove(&cancelled), Err(Error::Cancelled(_))));
        assert!(data.exists());
        remove(&gio::Cancellable::new()).unwrap();
        assert!(!data.exists());
    }
}
