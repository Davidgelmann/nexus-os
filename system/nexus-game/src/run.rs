//! `nexus-game run`: replaces itself with the game.

use std::ffi::{OsStr, OsString};
use std::fs;
use std::io::ErrorKind;
use std::os::unix::process::CommandExt;
use std::path::{Path, PathBuf};
use std::process::Command;

use crate::{Failure, find_program, gpu, note, state_folder};

#[derive(Debug, Default)]
pub struct Options {
    pub overlay: bool,
    pub record: bool,
    pub gpu: gpu::Choice,
}

/// What to start. Everything that is missing is a note, never an error.
#[derive(Debug, Default)]
struct Plan {
    wrappers: Vec<PathBuf>,
    variables: Vec<(&'static str, OsString)>,
    notes: Vec<String>,
}

/// Starts the command in place of this process, so signals and the exit code
/// need no forwarding. Returns only if that failed.
pub fn start(options: &Options, command: &[OsString]) -> Failure {
    let path = std::env::var_os("PATH");
    let gpus = gpu::find(Path::new("/sys/bus/pci/devices"));
    let plan = plan(
        options,
        &gpus,
        |name| std::env::var_os(name),
        |name| find_program(name, path.as_deref()),
    );
    for text in &plan.notes {
        note(text);
    }
    let program = plan
        .wrappers
        .iter()
        .map(|wrapper| wrapper.as_os_str())
        .chain(command.iter().map(OsString::as_os_str))
        .collect::<Vec<&OsStr>>();
    let mut error = execute(&program, &plan);
    if !plan.wrappers.is_empty() {
        note(&format!("Cannot start {}: {error}.", program[0].display()));
        error = execute(&program[plan.wrappers.len()..], &plan);
    }
    let code = if error.kind() == ErrorKind::NotFound {
        127
    } else {
        126
    };
    Failure::new(
        code,
        format!("Cannot start {}: {error}.", command[0].display()),
    )
}

fn execute(program: &[&OsStr], plan: &Plan) -> std::io::Error {
    Command::new(program[0])
        .args(&program[1..])
        .envs(plan.variables.iter().map(|(name, value)| (name, value)))
        .exec()
}

fn plan(
    options: &Options,
    gpus: &[gpu::Gpu],
    get: impl Fn(&str) -> Option<OsString>,
    find: impl Fn(&str) -> Option<PathBuf>,
) -> Plan {
    let mut plan = Plan::default();

    let chosen_by_user = [
        "DRI_PRIME",
        "__NV_PRIME_RENDER_OFFLOAD",
        "__VK_LAYER_NV_optimus",
    ]
    .iter()
    .any(|name| get(name).is_some());
    if options.gpu != gpu::Choice::Auto || !chosen_by_user {
        match gpu::environment(gpus, options.gpu) {
            Ok(variables) => plan.variables.extend(
                variables
                    .into_iter()
                    .map(|(name, value)| (name, value.into())),
            ),
            Err(message) => plan
                .notes
                .push(format!("{message} The game uses the default one.")),
        }
    }

    match find("gamemoderun") {
        Some(program) => plan.wrappers.push(program),
        None => plan
            .notes
            .push("GameMode is not installed. The game starts without it.".to_owned()),
    }

    if options.overlay || options.record {
        // Last, because its script looks at the name of the game.
        match find("mangohud") {
            Some(program) => {
                plan.wrappers.push(program);
                if options.record {
                    record(&mut plan, options.overlay, &get);
                }
            }
            None => plan.notes.push(
                "MangoHud is not installed. The game starts without overlay and recording."
                    .to_owned(),
            ),
        }
    }
    plan
}

/// Tells MangoHud to write every frame from the first second to the end.
fn record(plan: &mut Plan, overlay: bool, get: &impl Fn(&str) -> Option<OsString>) {
    let folder = state_folder("games", get).and_then(|folder| {
        fs::create_dir_all(&folder).map_err(|error| format!("{}: {error}", folder.display()))?;
        if folder.as_os_str().as_encoded_bytes().contains(&b',') {
            return Err(format!(
                "{}: MangoHud allows no comma in it",
                folder.display()
            ));
        }
        Ok(folder)
    });
    let folder = match folder {
        Ok(folder) => folder,
        Err(error) => {
            plan.notes.push(format!("Cannot record: {error}."));
            if !overlay {
                plan.wrappers.pop();
            }
            return;
        }
    };
    // Without read_cfg this variable replaces the settings file of the user.
    let mut settings = get("MANGOHUD_CONFIG")
        .filter(|settings| !settings.is_empty())
        .unwrap_or_else(|| "read_cfg".into());
    settings.push(",output_folder=");
    settings.push(&folder);
    // MangoHud writes nothing with no_display, so an unwanted overlay is empty
    // and transparent instead.
    settings.push(",autostart_log=1,log_interval=0,log_duration=0,no_display=0");
    if !overlay {
        settings.push(",legacy_layout=0,alpha=0,background_alpha=0");
    }
    plan.variables.push(("MANGOHUD_CONFIG", settings));
    plan.notes
        .push(format!("Recording frame times to {}.", folder.display()));
}

#[cfg(test)]
mod tests {
    use super::*;

    fn installed(name: &str) -> Option<PathBuf> {
        Some(Path::new("/usr/bin").join(name))
    }

    fn variable<'a>(plan: &'a Plan, name: &str) -> Option<&'a str> {
        plan.variables
            .iter()
            .find(|(key, _)| *key == name)
            .and_then(|(_, value)| value.to_str())
    }

    #[test]
    fn missing_tools_are_notes() {
        let options = Options {
            overlay: true,
            record: true,
            ..Options::default()
        };
        let plan = plan(&options, &[], |_| None, |_| None);
        assert!(plan.wrappers.is_empty() && plan.variables.is_empty());
        assert_eq!(plan.notes.len(), 2);
    }

    #[test]
    fn the_overlay_keeps_the_settings_of_the_user() {
        let options = Options {
            overlay: true,
            ..Options::default()
        };
        let plan = plan(&options, &[], |_| None, installed);
        assert_eq!(plan.wrappers.len(), 2);
        assert!(plan.wrappers[1].ends_with("mangohud"));
        assert!(plan.variables.is_empty() && plan.notes.is_empty());
    }

    #[test]
    fn a_recording_goes_to_the_state_folder() {
        let state = tempfile::tempdir().unwrap();
        let options = Options {
            record: true,
            ..Options::default()
        };
        let get = |name: &str| (name == "XDG_STATE_HOME").then(|| state.path().into());
        let plan = plan(&options, &[], get, installed);
        let folder = state.path().join("nexus/games");
        assert!(folder.is_dir());
        assert_eq!(
            variable(&plan, "MANGOHUD_CONFIG").unwrap(),
            format!(
                "read_cfg,output_folder={},autostart_log=1,log_interval=0,log_duration=0,\
                 no_display=0,legacy_layout=0,alpha=0,background_alpha=0",
                folder.display()
            )
        );
    }

    #[test]
    fn a_recording_adds_to_the_settings_in_the_environment() {
        let state = tempfile::tempdir().unwrap();
        let options = Options {
            overlay: true,
            record: true,
            ..Options::default()
        };
        let get = |name: &str| match name {
            "XDG_STATE_HOME" => Some(state.path().into()),
            "MANGOHUD_CONFIG" => Some("fps_only".into()),
            _ => None,
        };
        let plan = plan(&options, &[], get, installed);
        let settings = variable(&plan, "MANGOHUD_CONFIG").unwrap();
        assert!(settings.starts_with("fps_only,output_folder="));
        assert!(!settings.contains("alpha=0"));
    }

    #[test]
    fn a_recording_without_a_usable_folder_does_not_stop_the_game() {
        let state = tempfile::tempdir().unwrap();
        let options = Options {
            record: true,
            ..Options::default()
        };
        for folder in [None, Some(state.path().join("a,b"))] {
            let get = |name: &str| {
                folder
                    .clone()
                    .filter(|_| name == "XDG_STATE_HOME")
                    .map(Into::into)
            };
            let plan = plan(&options, &[], get, installed);
            assert_eq!(plan.wrappers.len(), 1);
            assert!(plan.notes[0].starts_with("Cannot record"));
        }
    }
}
