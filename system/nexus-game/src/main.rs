//! Starts games with the right settings and reports frame times.

mod benchmark;
mod files;
mod gpu;
mod report;
mod run;

use std::ffi::{OsStr, OsString};
use std::io::Write;
use std::path::{Path, PathBuf};
use std::process::ExitCode;

const HELP: &str = "\
Starts games with the right settings and reports frame times.

Usage:
  nexus-game run [--overlay] [--record] [--gpu auto|discrete|integrated] -- COMMAND...
  nexus-game report [--skip SECONDS] [--json] FILE...
  nexus-game compare [--skip SECONDS] [--json] A B
  nexus-game benchmark [--seconds N] [--json]

run        Starts COMMAND with GameMode and on the chosen graphics processor.
           Launch options in Steam: nexus-game run -- %command%
  --overlay  shows MangoHud's overlay in the game
  --record   writes the time of every frame to ~/.local/state/nexus/games
  --gpu      auto (default) prefers the discrete one of two processors
report     Shows the frame times of MangoHud logs, and how much the runs differ.
compare    Shows two logs side by side.
  --skip     leaves out the first SECONDS of each log
benchmark  Runs fixed scenes of vkmark and glmark2 and saves the result in
           ~/.local/state/nexus/benchmarks.
  --seconds  time for each scene, 1 to 600, default 10

  --json       prints JSON
  -h, --help   shows this help
  --version    shows the version

Exit codes: 0 success, 1 failed, 2 usage, 3 missing program. run: that of
COMMAND, or 126 if it cannot be started and 127 if it does not exist.
";

/// Why a command ended early, with its exit code.
#[derive(Debug)]
pub struct Failure {
    code: u8,
    message: String,
}

impl Failure {
    fn new(code: u8, message: impl Into<String>) -> Self {
        Self {
            code,
            message: message.into(),
        }
    }

    pub fn failed(message: impl Into<String>) -> Self {
        Self::new(1, message)
    }

    pub fn usage(message: impl Into<String>) -> Self {
        Self::new(2, format!("{} See nexus-game --help.", message.into()))
    }

    pub fn missing(message: impl Into<String>) -> Self {
        Self::new(3, message)
    }
}

/// Prints without a panic when the reader is gone, as in `report | head`.
pub fn print(text: &str) {
    let _ = std::io::stdout().write_all(text.as_bytes());
}

/// Prints a message for the person, where Steam's log has it too.
pub fn note(text: &str) {
    let _ = writeln!(std::io::stderr(), "nexus-game: {text}");
}

fn value(name: &str, arguments: &mut impl Iterator<Item = OsString>) -> Result<String, Failure> {
    arguments
        .next()
        .and_then(|value| value.into_string().ok())
        .ok_or_else(|| Failure::usage(format!("{name} needs a value.")))
}

fn run_command(mut arguments: impl Iterator<Item = OsString>) -> Result<(), Failure> {
    let mut options = run::Options::default();
    let mut command = Vec::new();
    while let Some(argument) = arguments.next() {
        match argument.to_str() {
            Some("--overlay") => options.overlay = true,
            Some("--record") => options.record = true,
            Some("--gpu") => {
                options.gpu = match value("--gpu", &mut arguments)?.as_str() {
                    "auto" => gpu::Choice::Auto,
                    "discrete" => gpu::Choice::Discrete,
                    "integrated" => gpu::Choice::Integrated,
                    other => return Err(Failure::usage(format!("Unknown --gpu: {other}."))),
                }
            }
            Some("--") => break,
            Some(other) if other.starts_with('-') => {
                return Err(Failure::usage(format!("Unknown option: {other}.")));
            }
            _ => {
                command.push(argument);
                break;
            }
        }
    }
    command.extend(arguments);
    if command.is_empty() {
        return Err(Failure::usage("No command given."));
    }
    Err(run::start(&options, &command))
}

fn report_command(
    mut arguments: impl Iterator<Item = OsString>,
    compare: bool,
) -> Result<(), Failure> {
    let mut json = false;
    let mut skip = 0.0;
    let mut files: Vec<PathBuf> = Vec::new();
    while let Some(argument) = arguments.next() {
        match argument.to_str() {
            Some("--json") => json = true,
            Some("--skip") => {
                skip = value("--skip", &mut arguments)?
                    .parse()
                    .ok()
                    .filter(|seconds: &f64| seconds.is_finite() && *seconds >= 0.0)
                    .ok_or_else(|| Failure::usage("--skip needs a number of seconds."))?;
            }
            Some("--") => {
                files.extend(arguments.by_ref().map(PathBuf::from));
            }
            Some(other) if other.starts_with('-') => {
                return Err(Failure::usage(format!("Unknown option: {other}.")));
            }
            _ => files.push(argument.into()),
        }
    }
    if compare && files.len() != 2 {
        return Err(Failure::usage("compare needs two files."));
    }
    if files.is_empty() {
        return Err(Failure::usage("report needs a file."));
    }
    let reports = files
        .iter()
        .map(|file| report::read(file, skip).map_err(Failure::failed))
        .collect::<Result<Vec<_>, _>>()?;
    print(&match (&reports[..], compare, json) {
        ([a, b], true, false) => report::compare_text(a, b),
        ([a, b], true, true) => report::pretty(&report::compare_json(a, b)),
        (all, _, false) => report::text(all),
        (all, _, true) => report::pretty(&report::json(all)),
    });
    Ok(())
}

fn benchmark_command(mut arguments: impl Iterator<Item = OsString>) -> Result<(), Failure> {
    let mut json = false;
    let mut seconds = 10;
    while let Some(argument) = arguments.next() {
        match argument.to_str() {
            Some("--json") => json = true,
            Some("--seconds") => {
                seconds = value("--seconds", &mut arguments)?
                    .parse()
                    .ok()
                    .filter(|seconds| (1..=600).contains(seconds))
                    .ok_or_else(|| Failure::usage("--seconds needs a number from 1 to 600."))?;
            }
            _ => {
                let other = argument.to_string_lossy();
                return Err(Failure::usage(format!("Unknown argument: {other}.")));
            }
        }
    }
    benchmark::start(seconds, json)
}

fn dispatch(mut arguments: impl Iterator<Item = OsString>) -> Result<(), Failure> {
    let command = arguments.next();
    match command.as_deref().and_then(OsStr::to_str) {
        Some("run") => run_command(arguments),
        Some("report") => report_command(arguments, false),
        Some("compare") => report_command(arguments, true),
        Some("benchmark") => benchmark_command(arguments),
        Some("-h" | "--help") => {
            print(HELP);
            Ok(())
        }
        Some("--version") => {
            print(concat!("nexus-game ", env!("CARGO_PKG_VERSION"), "\n"));
            Ok(())
        }
        _ => Err(Failure::usage("Say run, report, compare or benchmark.")),
    }
}

fn main() -> ExitCode {
    let arguments: Vec<OsString> = std::env::args_os().skip(1).collect();
    // A help option behind the command belongs to the game.
    let own = arguments.iter().take_while(|argument| *argument != "--");
    let is_run = arguments.first().is_some_and(|first| first == "run");
    let mut own = own.take(if is_run { 2 } else { usize::MAX });
    if own.any(|argument| argument == "--help" || argument == "-h") {
        print(HELP);
        return ExitCode::SUCCESS;
    }
    match dispatch(arguments.into_iter()) {
        Ok(()) => ExitCode::SUCCESS,
        Err(failure) => {
            note(&failure.message);
            ExitCode::from(failure.code)
        }
    }
}

/// The folder for results of one kind, below the state folder of the user.
pub fn state_folder(
    kind: &str,
    get: impl Fn(&str) -> Option<OsString>,
) -> Result<PathBuf, String> {
    let absolute = |name| {
        get(name)
            .map(PathBuf::from)
            .filter(|path| path.is_absolute())
    };
    absolute("XDG_STATE_HOME")
        .or_else(|| absolute("HOME").map(|home| home.join(".local/state")))
        .map(|state| state.join("nexus").join(kind))
        .ok_or_else(|| "HOME is not set".to_owned())
}

/// Finds a program in PATH or, where Debian puts GameMode, in /usr/games.
pub fn find_program(name: &str, path: Option<&OsStr>) -> Option<PathBuf> {
    std::env::split_paths(path.unwrap_or(OsStr::new("/usr/bin")))
        .chain([PathBuf::from("/usr/games")])
        .map(|folder| folder.join(name))
        .find(|file| files::is_executable(Path::new(file)))
}
