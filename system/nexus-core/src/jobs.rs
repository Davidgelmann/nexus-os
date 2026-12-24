//! Long-running work with progress, one final result and cancellation.
//!
//! A service creates [`Jobs`], forwards every [`Event`] to its D-Bus signals
//! and hands a [`Job`] to the task that does the work.

use std::collections::BTreeMap;
use std::sync::atomic::{AtomicU64, Ordering};
use std::sync::{Arc, Mutex, MutexGuard, PoisonError};
use std::time::{Duration, Instant};

use tokio::sync::mpsc;
use tokio_util::sync::CancellationToken;

use crate::{Dict, Error, Result, dict};

/// Progress signals are at least this far apart, unless the stage changes. The
/// last value of a pause follows when the pause ends.
const PROGRESS_INTERVAL: Duration = Duration::from_millis(200);

#[derive(Clone, Debug, PartialEq)]
pub enum Event {
    /// The `Jobs` property has another value.
    ListChanged,
    Progress {
        job: String,
        fraction: f64,
        stage: String,
    },
    Finished {
        job: String,
        result: Result<()>,
    },
}

#[derive(Debug)]
struct State {
    kind: String,
    fraction: f64,
    stage: String,
    /// `None` when the job cannot be cancelled.
    cancel: Option<CancellationToken>,
    last_signal: Option<Instant>,
    /// The values above changed after the last signal.
    unsent: bool,
    /// A task will send them.
    sender_waits: bool,
}

impl State {
    /// The time until the next signal may be sent.
    fn pause(&self) -> Duration {
        self.last_signal.map_or(Duration::ZERO, |last| {
            PROGRESS_INTERVAL.saturating_sub(last.elapsed())
        })
    }
}

#[derive(Debug)]
struct Inner {
    next: AtomicU64,
    running: Mutex<BTreeMap<String, State>>,
    events: mpsc::UnboundedSender<Event>,
}

impl Inner {
    fn running(&self) -> MutexGuard<'_, BTreeMap<String, State>> {
        self.running.lock().unwrap_or_else(PoisonError::into_inner)
    }

    fn send(&self, event: Event) {
        // The receiver only closes when the service stops.
        let _ = self.events.send(event);
    }

    /// The caller holds the lock, so no progress can follow the result.
    fn send_progress(&self, job: &str, state: &mut State) {
        state.last_signal = Some(Instant::now());
        state.unsent = false;
        self.send(Event::Progress {
            job: job.to_owned(),
            fraction: state.fraction,
            stage: state.stage.clone(),
        });
    }

    /// Sends what is unsent if it is time to. Returns how long to wait
    /// otherwise.
    fn send_later(&self, job: &str) -> Option<Duration> {
        let mut running = self.running();
        let state = running.get_mut(job)?;
        if state.unsent {
            let pause = state.pause();
            if !pause.is_zero() {
                return Some(pause);
            }
            self.send_progress(job, state);
        }
        state.sender_waits = false;
        None
    }
}

/// The running jobs of one service.
#[derive(Clone, Debug)]
pub struct Jobs {
    inner: Arc<Inner>,
}

impl Jobs {
    pub fn new() -> (Self, mpsc::UnboundedReceiver<Event>) {
        let (events, receiver) = mpsc::unbounded_channel();
        let inner = Arc::new(Inner {
            next: AtomicU64::new(1),
            running: Mutex::default(),
            events,
        });
        (Self { inner }, receiver)
    }

    /// Registers a job. Dropping it without [`Job::finish`] reports a failure.
    pub fn start(&self, kind: &str, cancellable: bool) -> Job {
        self.register(&mut self.inner.running(), kind, cancellable)
    }

    fn register(
        &self,
        running: &mut BTreeMap<String, State>,
        kind: &str,
        cancellable: bool,
    ) -> Job {
        let id = self.inner.next.fetch_add(1, Ordering::Relaxed).to_string();
        let cancel = CancellationToken::new();
        running.insert(
            id.clone(),
            State {
                kind: kind.to_owned(),
                fraction: -1.0,
                stage: String::new(),
                cancel: cancellable.then(|| cancel.clone()),
                last_signal: None,
                unsent: false,
                sender_waits: false,
            },
        );
        self.inner.send(Event::ListChanged);
        tracing::info!(job = id, kind, "job started");
        Job {
            id,
            cancel,
            inner: self.inner.clone(),
            finished: false,
        }
    }

    /// Like [`Jobs::start`], but fails while any other job runs.
    pub fn start_exclusive(&self, kind: &str, cancellable: bool) -> Result<Job> {
        // One lock for both steps, so that two callers cannot both start.
        let mut running = self.inner.running();
        if let Some(state) = running.values().next() {
            return Err(Error::Busy(format!("a {} job is running", state.kind)));
        }
        Ok(self.register(&mut running, kind, cancellable))
    }

    pub fn cancel(&self, job: &str) -> Result<()> {
        let running = self.inner.running();
        let state = running
            .get(job)
            .ok_or_else(|| Error::NotFound(format!("no running job {job}")))?;
        let token = state
            .cancel
            .as_ref()
            .ok_or_else(|| Error::Busy("this job cannot be cancelled now".into()))?;
        token.cancel();
        Ok(())
    }

    /// The value of the `Jobs` property.
    pub fn list(&self) -> Vec<Dict> {
        self.inner
            .running()
            .iter()
            .map(|(id, state)| {
                dict! {
                    "id" => id.as_str(),
                    "kind" => state.kind.as_str(),
                    "fraction" => state.fraction,
                    "stage" => state.stage.as_str(),
                    "cancellable" => state.cancel.is_some(),
                }
            })
            .collect()
    }
}

/// One running job, owned by the task that does the work.
#[derive(Debug)]
pub struct Job {
    id: String,
    cancel: CancellationToken,
    inner: Arc<Inner>,
    finished: bool,
}

impl Job {
    pub fn id(&self) -> &str {
        &self.id
    }

    /// Fires when a client cancels the job. The task then has to stop and
    /// finish with [`Error::Cancelled`].
    pub fn cancel_token(&self) -> CancellationToken {
        self.cancel.clone()
    }

    /// Allows or forbids [`Jobs::cancel`] from now on. A cancellation that was
    /// accepted before stays in force.
    pub fn set_cancellable(&self, cancellable: bool) {
        let mut running = self.inner.running();
        let Some(state) = running.get_mut(&self.id) else {
            return;
        };
        if state.cancel.is_some() != cancellable {
            state.cancel = cancellable.then(|| self.cancel.clone());
            self.inner.send(Event::ListChanged);
        }
    }

    /// Reports progress. `fraction` is 0 to 1, or negative while unknown.
    pub fn progress(&mut self, fraction: f64, stage: &str) {
        let fraction = if fraction < 0.0 || fraction.is_nan() {
            -1.0
        } else {
            fraction.min(1.0)
        };
        let mut running = self.inner.running();
        let Some(state) = running.get_mut(&self.id) else {
            return;
        };
        let new_stage = state.stage != stage;
        if !new_stage && state.fraction == fraction {
            return;
        }
        state.fraction = fraction;
        stage.clone_into(&mut state.stage);
        state.unsent = true;
        let pause = state.pause();
        if new_stage || pause.is_zero() {
            self.inner.send_progress(&self.id, state);
        } else if !state.sender_waits
            // Without a runtime the value waits for the next call.
            && let Ok(runtime) = tokio::runtime::Handle::try_current()
        {
            state.sender_waits = true;
            let (inner, id) = (self.inner.clone(), self.id.clone());
            runtime.spawn(async move {
                let mut wait = Some(pause);
                while let Some(pause) = wait {
                    tokio::time::sleep(pause).await;
                    wait = inner.send_later(&id);
                }
            });
        }
    }

    pub fn finish(mut self, result: Result<()>) {
        self.end(result);
    }

    fn end(&mut self, result: Result<()>) {
        if std::mem::replace(&mut self.finished, true) {
            return;
        }
        self.inner.running().remove(&self.id);
        match &result {
            Ok(()) => tracing::info!(job = self.id, "job finished"),
            Err(error) => tracing::warn!(job = self.id, %error, "job failed"),
        }
        self.inner.send(Event::ListChanged);
        self.inner.send(Event::Finished {
            job: self.id.clone(),
            result,
        });
    }
}

impl Drop for Job {
    fn drop(&mut self) {
        self.end(Err(Error::Failed("the job stopped unexpectedly".into())));
    }
}

/// The arguments of the `JobFinished` signal after the job ID.
pub fn finished_arguments(result: &Result<()>) -> (bool, String, String) {
    match result {
        Ok(()) => (true, String::new(), String::new()),
        Err(error) => (false, error.dbus_name(), error.message()),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn drain(receiver: &mut mpsc::UnboundedReceiver<Event>) -> Vec<Event> {
        std::iter::from_fn(|| receiver.try_recv().ok()).collect()
    }

    #[test]
    fn reports_one_result() {
        let (jobs, mut events) = Jobs::new();
        let mut job = jobs.start("install", true);
        let id = job.id().to_owned();
        job.progress(0.5, "downloading");
        assert_eq!(jobs.list().len(), 1);
        job.finish(Ok(()));
        assert!(jobs.list().is_empty());
        let finished: Vec<_> = drain(&mut events)
            .into_iter()
            .filter(|event| matches!(event, Event::Finished { .. }))
            .collect();
        assert_eq!(
            finished,
            [Event::Finished {
                job: id,
                result: Ok(())
            }]
        );
    }

    #[test]
    fn a_dropped_job_fails() {
        let (jobs, mut events) = Jobs::new();
        drop(jobs.start("check", false));
        assert!(drain(&mut events).iter().any(|event| matches!(
            event,
            Event::Finished {
                result: Err(Error::Failed(_)),
                ..
            }
        )));
    }

    #[test]
    fn progress_is_limited_but_stages_are_not() {
        let (jobs, mut events) = Jobs::new();
        let mut job = jobs.start("install", true);
        for step in 0..100 {
            job.progress(f64::from(step) / 100.0, "downloading");
        }
        job.progress(2.0, "installing");
        let progress: Vec<_> = drain(&mut events)
            .into_iter()
            .filter_map(|event| match event {
                Event::Progress {
                    fraction, stage, ..
                } => Some((fraction, stage)),
                _ => None,
            })
            .collect();
        assert!(progress.len() < 10, "{progress:?}");
        assert_eq!(progress.last(), Some(&(1.0, "installing".to_owned())));
    }

    #[tokio::test]
    async fn the_last_progress_arrives() {
        let (jobs, mut events) = Jobs::new();
        let mut job = jobs.start("install", true);
        for step in 0..=100 {
            job.progress(f64::from(step) / 100.0, "downloading");
        }
        // The job is silent now, but still runs.
        let last = async {
            let mut signals = 0;
            while let Some(event) = events.recv().await {
                if let Event::Progress { fraction, .. } = event {
                    signals += 1;
                    if fraction == 1.0 {
                        break;
                    }
                }
            }
            signals
        };
        let signals = tokio::time::timeout(Duration::from_secs(10), last)
            .await
            .unwrap();
        assert!(signals < 10, "{signals} signals");
        // Nothing follows the result.
        job.progress(0.5, "downloading");
        job.finish(Ok(()));
        tokio::time::sleep(2 * PROGRESS_INTERVAL).await;
        assert!(matches!(
            drain(&mut events).last(),
            Some(Event::Finished { .. })
        ));
    }

    #[test]
    fn a_job_changes_whether_it_can_be_cancelled() {
        let (jobs, mut events) = Jobs::new();
        let job = jobs.start("install", true);
        drain(&mut events);
        job.set_cancellable(true);
        assert!(drain(&mut events).is_empty(), "nothing has changed");
        job.set_cancellable(false);
        assert_eq!(drain(&mut events), [Event::ListChanged]);
        assert!(matches!(jobs.cancel(job.id()), Err(Error::Busy(_))));
        assert!(!job.cancel_token().is_cancelled());
        job.set_cancellable(true);
        jobs.cancel(job.id()).unwrap();
        assert!(job.cancel_token().is_cancelled());
    }

    #[test]
    fn cancels_only_what_allows_it() {
        let (jobs, _events) = Jobs::new();
        let first = jobs.start("check", true);
        assert!(matches!(
            jobs.start_exclusive("install", true),
            Err(Error::Busy(_))
        ));
        jobs.cancel(first.id()).unwrap();
        assert!(first.cancel_token().is_cancelled());
        first.finish(Err(Error::Cancelled(String::new())));
        let fixed = jobs.start_exclusive("install", false).unwrap();
        assert!(matches!(jobs.cancel(fixed.id()), Err(Error::Busy(_))));
        assert!(matches!(jobs.cancel("99"), Err(Error::NotFound(_))));
    }
}
