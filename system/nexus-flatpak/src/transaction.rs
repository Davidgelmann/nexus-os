//! Installs, updates and removes refs, and fetches catalogue data.
//!
//! `FlatpakTransaction` adds runtimes and extensions by itself. Everything here
//! blocks and belongs on a thread of `crate::thread`.

use std::cell::{Cell, RefCell};
use std::collections::BTreeMap;
use std::rc::Rc;
use std::sync::Arc;
use std::sync::atomic::{AtomicU8, Ordering};

use libflatpak::glib::{self, value::ToValue};
use libflatpak::prelude::*;
use libflatpak::{
    Installation, InstalledRef, Transaction, TransactionErrorDetails, TransactionOperation,
    TransactionOperationType, gio,
};
use nexus_core::{Dict, Error, Result, dict};

use crate::error::{from_glib, message};
use crate::installation::text;

/// The binding calls this flag `FATAL`, but it is
/// `FLATPAK_TRANSACTION_ERROR_DETAILS_NON_FATAL`.
const NON_FATAL: TransactionErrorDetails = TransactionErrorDetails::FATAL;

/// Every operation counts at least this much for the progress, so that small
/// ones and removals move it too.
const MIN_WEIGHT: f64 = 1_000_000.0;

/// Decides once whether a job may change something or has been given up.
#[derive(Debug, Default)]
pub struct Gate(AtomicU8);

impl Gate {
    const CHANGING: u8 = 1;
    const GIVEN_UP: u8 = 2;

    fn enter(&self, state: u8) -> bool {
        let entered = self
            .0
            .compare_exchange(0, state, Ordering::AcqRel, Ordering::Acquire);
        entered.is_ok() || entered == Err(state)
    }

    /// Called before the first change. False if nobody waits for it any more.
    fn change(&self) -> bool {
        self.enter(Self::CHANGING)
    }

    /// False if the job is changing something, so that its end matters.
    pub fn give_up(&self) -> bool {
        self.enter(Self::GIVEN_UP)
    }
}

/// Receives the fraction, negative while unknown, and the stage.
pub type Report = Rc<dyn Fn(f64, &'static str)>;

#[derive(Clone, Debug, PartialEq)]
pub enum Change {
    Install { remote: String, reference: String },
    Uninstall { reference: String },
    Update { references: Vec<String> },
    UpdateAll,
}

/// An installed ref for which its remote has something newer.
#[derive(Clone, Debug, PartialEq)]
pub struct UpdateInfo {
    pub reference: String,
    pub id: String,
    pub name: String,
    pub download: u64,
    /// The new commit. Empty if only a missing extension has to be added.
    pub commit: String,
}

impl UpdateInfo {
    pub fn dict(&self) -> Dict {
        dict! {
            "ref" => self.reference.as_str(),
            "id" => self.id.as_str(),
            "name" => self.name.as_str(),
            "downloadBytes" => self.download,
        }
    }
}

/// The first failure decides the result. The others are counted.
#[derive(Default)]
struct Failures {
    first: Option<Error>,
    more: usize,
}

impl Failures {
    fn add(&mut self, what: &str, error: &glib::Error) {
        let error = from_glib(error);
        tracing::warn!(what, error = error.message(), "a Flatpak operation failed");
        if self.first.is_none() {
            self.first = Some(prefixed(what, error));
        } else {
            self.more += 1;
        }
    }

    fn result(self) -> Result<()> {
        match self.first {
            None => Ok(()),
            Some(error) if self.more == 0 => Err(error),
            Some(error) => {
                let text = format!("{} (and {} more failures)", error.message(), self.more);
                Err(with_message(error, text))
            }
        }
    }
}

fn prefixed(what: &str, error: Error) -> Error {
    let text = format!("{what}: {}", error.message());
    with_message(error, text)
}

fn with_message(error: Error, text: String) -> Error {
    match error {
        Error::NotAvailable(_) => Error::NotAvailable(text),
        Error::NotAuthorized(_) => Error::NotAuthorized(text),
        Error::InvalidArgument(_) => Error::InvalidArgument(text),
        Error::NotFound(_) => Error::NotFound(text),
        Error::Busy(_) => Error::Busy(text),
        Error::Cancelled(_) => Error::Cancelled(text),
        Error::Failed(_) | Error::ZBus(_) => Error::Failed(text),
    }
}

fn cancelled() -> Error {
    Error::Cancelled("the job was cancelled".into())
}

/// Turns operations of different size into one fraction.
#[derive(Default)]
struct Progress {
    total: Cell<f64>,
    done: Cell<f64>,
    current: Cell<f64>,
    stage: Cell<&'static str>,
}

impl Progress {
    fn begin(&self, weight: f64, stage: &'static str) {
        self.done.set(self.done.get() + self.current.get());
        self.current.set(weight);
        self.stage.set(stage);
    }

    /// `percent` is the progress of the current operation.
    fn fraction(&self, percent: i32) -> f64 {
        let part = f64::from(percent.clamp(0, 100)) / 100.0;
        // Operations can be added late, so the total may be too small.
        let total = self.total.get().max(self.done.get() + self.current.get());
        if total > 0.0 {
            (self.done.get() + self.current.get() * part) / total
        } else {
            -1.0
        }
    }
}

fn weight(operation: &TransactionOperation) -> f64 {
    // Precise enough for a progress bar.
    #[allow(clippy::cast_precision_loss)]
    let size = operation.download_size() as f64;
    size.max(MIN_WEIGHT)
}

fn stage(operation: &TransactionOperation) -> &'static str {
    match operation.operation_type() {
        TransactionOperationType::Update => "updating",
        TransactionOperationType::Uninstall => "removing",
        _ => "installing",
    }
}

/// Makes the change and waits until it is done.
pub fn change(
    installation: &Installation,
    change: &Change,
    cancellable: &gio::Cancellable,
    gate: &Arc<Gate>,
    report: &Report,
) -> Result<()> {
    report(-1.0, "preparing");
    let transaction = Transaction::for_installation(installation, Some(cancellable))
        .map_err(|error| from_glib(&error))?;
    let failures = Rc::new(RefCell::new(Failures::default()));
    let mut keep_going = false;
    match change {
        Change::Install { remote, reference } => transaction
            .add_install(remote, reference, &[])
            .map_err(|error| from_glib(&error))?,
        Change::Uninstall { reference } => transaction
            .add_uninstall(reference)
            .map_err(|error| from_glib(&error))?,
        Change::Update { references } => {
            // The updates do not depend on each other.
            keep_going = true;
            add_updates(
                installation,
                &transaction,
                Some(references),
                &failures,
                cancellable,
            )?;
        }
        Change::UpdateAll => {
            keep_going = true;
            add_updates(installation, &transaction, None, &failures, cancellable)?;
        }
    }
    if cancellable.is_cancelled() {
        return Err(cancelled());
    }

    let refused = refuse_sign_in(&transaction);
    choose_first_remote(&transaction);
    report_end_of_life(&transaction);
    report_progress(&transaction, gate, report);
    let result = run(&transaction, cancellable, &failures, keep_going);
    if let (Err(_), Some(remote)) = (&result, refused.take())
        && !cancellable.is_cancelled()
    {
        return Err(Error::NotAuthorized(format!(
            "the remote {remote} asks for a sign-in, which NEXUS does not support"
        )));
    }
    result
}

fn run(
    transaction: &Transaction,
    cancellable: &gio::Cancellable,
    failures: &Rc<RefCell<Failures>>,
    keep_going: bool,
) -> Result<()> {
    transaction.connect_operation_error({
        let failures = failures.clone();
        let cancellable = cancellable.clone();
        move |_, operation, error, details| {
            let what = text(operation.get_ref());
            if cancellable.is_cancelled() {
                return false;
            }
            if details.contains(NON_FATAL) {
                // For example a missing translation. The application works.
                tracing::warn!(what, error = message(error), "an optional part failed");
                return true;
            }
            // An operation is skipped because the one it needs has failed.
            let mut failures = failures.borrow_mut();
            if failures.first.is_none() || !error.matches(libflatpak::Error::Skipped) {
                failures.add(&what, error);
            }
            keep_going
        }
    });
    let result = transaction.run(Some(cancellable));
    // Work that was complete before it could be cancelled is a success.
    if result.is_err() && cancellable.is_cancelled() {
        return Err(cancelled());
    }
    let failures = failures.take();
    if failures.first.is_some() {
        // libflatpak only says "aborted" or nothing at all then.
        return failures.result();
    }
    result.map_err(|error| from_glib(&error))
}

/// Adds the given refs or all installed ones. A remote that cannot be reached
/// must not keep the others from updating.
fn add_updates(
    installation: &Installation,
    transaction: &Transaction,
    wanted: Option<&[String]>,
    failures: &RefCell<Failures>,
    cancellable: &gio::Cancellable,
) -> Result<Vec<InstalledRef>> {
    let installed = installation
        .list_installed_refs(gio::Cancellable::NONE)
        .map_err(|error| from_glib(&error))?;
    let languages: Vec<String> = installation
        .default_languages()
        .map_err(|error| from_glib(&error))?
        .into_iter()
        .map(String::from)
        .collect();
    if let Some(wanted) = wanted {
        for reference in wanted {
            let known = |installed: &InstalledRef| text(installed.format_ref()) == *reference;
            if !installed.iter().any(known) {
                return Err(Error::NotFound(format!("{reference} is not installed")));
            }
        }
    }
    // libflatpak treats installed refs of a remote that it cannot reach as up to
    // date and only prints a warning, so each remote is asked first.
    let mut reachable: BTreeMap<String, bool> = BTreeMap::new();
    for installed in &installed {
        let reference = text(installed.format_ref());
        if wanted.is_some_and(|wanted| !wanted.contains(&reference)) {
            continue;
        }
        let remote = text(installed.origin());
        let reachable = *reachable.entry(remote).or_insert_with_key(|remote| {
            check_remote(installation, remote, installed, cancellable)
                .map_err(|error| failures.borrow_mut().add(remote, &error))
                .is_ok()
        });
        if !reachable {
            continue;
        }
        let current: Vec<String> = installed.subpaths().into_iter().map(String::from).collect();
        let subpaths = subpaths_for_update(&text(installed.name()), current, &languages);
        let subpaths: Vec<&str> = subpaths.iter().map(String::as_str).collect();
        match transaction.add_update(&reference, &subpaths, None) {
            Ok(()) => {}
            Err(error) if wanted.is_none() && error.matches(libflatpak::Error::RemoteNotFound) => {
                // Installed from a file. There is nowhere to look for updates.
                tracing::info!(reference, "no remote to update from");
            }
            Err(error) => failures.borrow_mut().add(&reference, &error),
        }
    }
    Ok(installed)
}

/// Asks the remote of `installed` for it. Fails if there is no answer.
fn check_remote(
    installation: &Installation,
    remote: &str,
    installed: &InstalledRef,
    cancellable: &gio::Cancellable,
) -> std::result::Result<(), glib::Error> {
    match installation.remote_by_name(remote, Some(cancellable)) {
        // Neither has updates.
        Ok(remote) if remote.is_disabled() => return Ok(()),
        Err(error) if error.matches(libflatpak::Error::RemoteNotFound) => return Ok(()),
        Err(error) => return Err(error),
        Ok(_) => {}
    }
    let answer = installation.fetch_remote_ref_sync(
        remote,
        installed.kind(),
        &text(installed.name()),
        installed.arch().as_deref(),
        installed.branch().as_deref(),
        Some(cancellable),
    );
    match answer {
        // The remote answers but no longer has it.
        Err(error) if error.matches(libflatpak::Error::RefNotFound) => Ok(()),
        Err(error) => Err(error),
        Ok(_) => Ok(()),
    }
}

/// Which parts of a ref to update. libflatpak would work this out by itself for
/// `NULL`, but the binding can only pass a list, and an empty list means all
/// parts: it would download every language of every application.
fn subpaths_for_update(id: &str, current: Vec<String>, languages: &[String]) -> Vec<String> {
    if current.is_empty() || !id.ends_with(".Locale") {
        return current;
    }
    if languages.is_empty() {
        // The installation is set up to have all languages.
        return Vec::new();
    }
    let mut all = current;
    for language in languages {
        let path = if language.starts_with('/') {
            language.clone()
        } else {
            format!("/{language}")
        };
        if !all.contains(&path) {
            all.push(path);
        }
    }
    all.sort();
    all
}

/// Looks for updates without installing them.
pub fn find_updates(
    installation: &Installation,
    cancellable: &gio::Cancellable,
) -> Result<(Vec<UpdateInfo>, Result<()>)> {
    let transaction = Transaction::for_installation(installation, Some(cancellable))
        .map_err(|error| from_glib(&error))?;
    let failures = RefCell::new(Failures::default());
    let installed = add_updates(installation, &transaction, None, &failures, cancellable)?;
    if cancellable.is_cancelled() {
        return Err(cancelled());
    }
    let updates = Rc::new(RefCell::new(Vec::new()));
    transaction.connect_ready_pre_auth({
        let updates = updates.clone();
        move |transaction| {
            updates.replace(collect_updates(&transaction.operations(), &installed));
            // Nothing is changed: this ends the transaction.
            false
        }
    });
    choose_first_remote(&transaction);
    match transaction.run(Some(cancellable)) {
        Ok(()) => {}
        Err(error) if error.matches(libflatpak::Error::Aborted) => {}
        Err(_) if cancellable.is_cancelled() => return Err(cancelled()),
        Err(error) => failures.borrow_mut().add("looking for updates", &error),
    }
    let updates = updates.take();
    Ok((updates, failures.into_inner().result()))
}

fn collect_updates(
    operations: &[TransactionOperation],
    installed: &[InstalledRef],
) -> Vec<UpdateInfo> {
    let mut updates: Vec<UpdateInfo> = Vec::new();
    let mut additions = Vec::new();
    for operation in operations {
        // Removals are of runtimes that the updates make superfluous.
        if operation.operation_type() == TransactionOperationType::Uninstall {
            continue;
        }
        let reference = text(operation.get_ref());
        let download = operation.download_size();
        let Some(installed) = installed
            .iter()
            .find(|installed| text(installed.format_ref()) == reference)
        else {
            additions.push((reference, download));
            continue;
        };
        let commit = text(operation.commit());
        updates.push(UpdateInfo {
            commit: if commit == text(installed.commit()) {
                String::new()
            } else {
                commit
            },
            download,
            ..update_info(installed)
        });
    }
    for (reference, download) in additions {
        // A new extension belongs to the application or runtime whose ID it
        // continues. New runtimes come with an update that is in the list.
        let id = reference.split('/').nth(1).unwrap_or_default();
        let owner = installed.iter().find(|installed| {
            id.strip_prefix(text(installed.name()).as_str())
                .is_some_and(|rest| rest.starts_with('.'))
        });
        let Some(owner) = owner.map(update_info) else {
            tracing::info!(reference, "an update needs this in addition");
            continue;
        };
        let known = updates
            .iter_mut()
            .find(|update| update.reference == owner.reference);
        match known {
            Some(update) => update.download += download,
            None => updates.push(UpdateInfo { download, ..owner }),
        }
    }
    updates.sort_by(|a, b| a.reference.cmp(&b.reference));
    updates
}

fn update_info(installed: &InstalledRef) -> UpdateInfo {
    let id = text(installed.name());
    let name = text(installed.appdata_name());
    UpdateInfo {
        reference: text(installed.format_ref()),
        name: if name.is_empty() { id.clone() } else { name },
        id,
        download: 0,
        commit: String::new(),
    }
}

/// Fetches the catalogue of each remote. One that fails does not stop the
/// others.
pub fn fetch_catalogues(
    installation: &Installation,
    cancellable: &gio::Cancellable,
    report: &Report,
) -> Result<()> {
    let remotes: Vec<String> = installation
        .list_remotes(Some(cancellable))
        .map_err(|error| from_glib(&error))?
        .iter()
        .filter(|remote| !remote.is_disabled() && !remote.is_noenumerate())
        .map(|remote| text(remote.name()))
        .collect();
    let mut failures = Failures::default();
    let count = u32::try_from(remotes.len()).unwrap_or(u32::MAX);
    for (index, remote) in (0_u32..).zip(&remotes) {
        let mut progress = |_: &str, percent: u32, estimating: bool| {
            let part = if estimating {
                0.0
            } else {
                f64::from(percent.min(100)) / 100.0
            };
            // The rest is for the search for updates.
            report(
                0.9 * (f64::from(index) + part) / f64::from(count),
                "fetching catalogues",
            );
        };
        progress("", 0, true);
        let result = installation.update_appstream_full_sync(
            remote,
            None,
            Some(&mut progress),
            Some(cancellable),
        );
        if cancellable.is_cancelled() {
            return Err(cancelled());
        }
        match result {
            // Small repositories often have none. libflatpak says the same when it
            // cannot reach the remote, so ask for something else.
            Err(error) if error.matches(libflatpak::Error::RefNotFound) => {
                match installation.list_remote_refs_sync(remote, Some(cancellable)) {
                    Ok(_) => tracing::warn!(remote, "this remote has no catalogue"),
                    Err(error) => failures.add(&format!("catalogue of {remote}"), &error),
                }
            }
            Err(error) => failures.add(&format!("catalogue of {remote}"), &error),
            Ok(()) => {}
        }
    }
    report(0.9, "looking for updates");
    failures.result()
}

fn report_progress(transaction: &Transaction, gate: &Arc<Gate>, report: &Report) {
    let progress = Rc::new(Progress::default());
    transaction.connect_ready({
        let (progress, gate) = (progress.clone(), gate.clone());
        move |transaction| {
            progress
                .total
                .set(transaction.operations().iter().map(weight).sum());
            // Nothing is changed before this.
            gate.change()
        }
    });
    let report = report.clone();
    transaction.connect_new_operation(move |_, operation, details| {
        progress.begin(weight(operation), stage(operation));
        report(progress.fraction(0), progress.stage.get());
        details.set_update_frequency(250);
        details.connect_changed({
            let (progress, report) = (progress.clone(), report.clone());
            move |details| report(progress.fraction(details.progress()), progress.stage.get())
        });
    });
}

/// Refuses web sign-ins, passwords and new authenticators. Gives the remote
/// that asked.
fn refuse_sign_in(transaction: &Transaction) -> Rc<RefCell<Option<String>>> {
    let refused = Rc::new(RefCell::new(None));
    for (signal, answer) in [
        ("webflow-start", Some(false)),
        ("basic-auth-start", Some(false)),
        ("install-authenticator", None),
    ] {
        let refused = refused.clone();
        transaction.connect_local(signal, false, move |values| {
            let remote = values
                .get(1)
                .and_then(|value| value.get::<Option<String>>().ok().flatten())
                .unwrap_or_default();
            tracing::warn!(remote, signal, "refused a sign-in");
            refused.replace(Some(remote));
            answer.map(|answer| answer.to_value())
        });
    }
    refused
}

/// Takes the runtime from the first remote that has it. The list starts with the
/// remote of the application unless another one has a higher priority.
fn choose_first_remote(transaction: &Transaction) {
    transaction.connect_local("choose-remote-for-ref", false, |_| Some(0_i32.to_value()));
}

/// The binding's own function for this signal does not allow for the texts to be
/// missing, which they often are.
fn report_end_of_life(transaction: &Transaction) {
    transaction.connect_local("end-of-lifed", false, |values| {
        let argument = |index: usize| {
            values
                .get(index)
                .and_then(|value| value.get::<Option<String>>().ok().flatten())
                .unwrap_or_default()
        };
        tracing::warn!(
            reference = argument(1),
            reason = argument(2),
            replacement = argument(3),
            "this Flatpak ref is no longer maintained"
        );
        None
    });
}

#[cfg(test)]
mod tests {
    use super::*;

    fn strings(list: &[&str]) -> Vec<String> {
        list.iter().map(|&text| text.to_owned()).collect()
    }

    #[test]
    fn updates_keep_their_parts() {
        let german = strings(&["de"]);
        // Everything stays everything.
        assert!(subpaths_for_update("org.a.App", vec![], &german).is_empty());
        assert!(subpaths_for_update("org.a.App.Locale", vec![], &german).is_empty());
        assert_eq!(
            subpaths_for_update("org.a.App", strings(&["/x"]), &german),
            ["/x"]
        );
        assert_eq!(
            subpaths_for_update(
                "org.a.App.Locale",
                strings(&["/en"]),
                &strings(&["en", "de"])
            ),
            ["/de", "/en"]
        );
        assert!(subpaths_for_update("org.a.App.Locale", strings(&["/en"]), &[]).is_empty());
    }

    #[test]
    fn a_job_is_given_up_or_changes_something() {
        let gate = Gate::default();
        assert!(gate.change());
        assert!(gate.change());
        assert!(!gate.give_up());
        let gate = Gate::default();
        assert!(gate.give_up());
        assert!(!gate.change());
    }

    #[test]
    fn progress_follows_the_size() {
        let progress = Progress::default();
        assert_eq!(progress.fraction(50), -1.0);
        progress.total.set(4.0);
        progress.begin(3.0, "installing");
        assert_eq!(progress.fraction(0), 0.0);
        assert_eq!(progress.fraction(100), 0.75);
        progress.begin(1.0, "installing");
        assert_eq!(progress.fraction(0), 0.75);
        assert_eq!(progress.fraction(200), 1.0);
        // An operation that was not planned.
        progress.begin(1.0, "installing");
        assert_eq!(progress.fraction(100), 1.0);
    }

    #[test]
    fn the_first_failure_is_the_result() {
        let mut failures = Failures::default();
        failures.add(
            "one",
            &glib::Error::new(libflatpak::Error::RefNotFound, "gone"),
        );
        failures.add(
            "two",
            &glib::Error::new(libflatpak::Error::OutOfSpace, "full"),
        );
        assert_eq!(
            failures.result(),
            Err(Error::NotFound("one: gone (and 1 more failures)".into()))
        );
        assert_eq!(Failures::default().result(), Ok(()));
    }
}
