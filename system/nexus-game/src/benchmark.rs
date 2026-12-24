//! `nexus-game benchmark`: the same scenes on every computer.

use std::fmt::Write;
use std::fs;
use std::io::{BufRead, BufReader};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::time::{SystemTime, UNIX_EPOCH};

use serde_json::{Value, json};

use crate::report::{is_software, pretty};
use crate::{Failure, files, find_program, gpu, note, print, state_folder};

const SIZE: &str = "1920x1080";

struct Tool {
    name: &'static str,
    api: &'static str,
    /// Changing a scene makes old results incomparable.
    scenes: &'static [&'static str],
    /// The labels of the names of the processor and the driver in the output.
    device: &'static str,
    driver: &'static str,
}

const TOOLS: [Tool; 2] = [
    Tool {
        name: "vkmark",
        api: "Vulkan",
        scenes: &[
            "vertex",
            "texture:anisotropy=16",
            "shading:shading=phong",
            "effect2d:kernel=blur:background-resolution=1920x1080",
            "desktop:background-resolution=1920x1080",
        ],
        device: "Device Name",
        driver: "Driver Version",
    },
    Tool {
        name: "glmark2-es2-wayland",
        api: "OpenGL ES",
        scenes: &["build", "texture", "shading:shading=phong", "terrain"],
        device: "GL_RENDERER",
        driver: "GL_VERSION",
    },
];

pub fn start(seconds: u32, as_json: bool) -> Result<(), Failure> {
    let path = std::env::var_os("PATH");
    let installed: Vec<(&Tool, PathBuf)> = TOOLS
        .iter()
        .filter_map(|tool| Some((tool, find_program(tool.name, path.as_deref())?)))
        .collect();
    if installed.is_empty() {
        return Err(Failure::missing(
            "Install vkmark or glmark2-es2-wayland first.",
        ));
    }
    let folder = state_folder("benchmarks", |name| std::env::var_os(name))
        .and_then(|folder| {
            fs::create_dir_all(&folder)
                .map(|()| folder.clone())
                .map_err(|error| format!("{}: {error}", folder.display()))
        })
        .map_err(|error| Failure::failed(format!("Cannot save results: {error}.")))?;

    // Read before the load changes anything.
    let system = system_facts();
    let started = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map_or(0, |time| time.as_secs());
    let results: Vec<Value> = installed
        .iter()
        .map(|(tool, program)| {
            let time = seconds as usize * tool.scenes.len();
            note(&format!("{} runs for about {time} seconds.", tool.name));
            run(tool, program, seconds)
        })
        .collect();
    let failed = results.iter().all(|result| !result["error"].is_null());
    let result = json!({
        "format": 1,
        "time": timestamp(started),
        "seconds_per_scene": seconds,
        "size": SIZE,
        "system": system,
        "results": results,
    });
    if failed {
        return Err(Failure::failed("No benchmark finished. Nothing was saved."));
    }

    let file = folder.join(format!("{}.json", timestamp(started).replace(':', "-")));
    fs::write(&file, pretty(&result))
        .map_err(|error| Failure::failed(format!("{}: {error}.", file.display())))?;
    print(&if as_json {
        pretty(&result)
    } else {
        text(&result)
    });
    note(&format!("Saved {}.", file.display()));
    Ok(())
}

fn run(tool: &Tool, program: &Path, seconds: u32) -> Value {
    let mut command = Command::new(program);
    command.args(["--size", SIZE]);
    for scene in tool.scenes {
        command.arg("-b").arg(format!("{scene}:duration={seconds}"));
    }
    let output = (|| {
        let mut child = command.stdout(Stdio::piped()).spawn()?;
        let mut output = String::new();
        for line in child
            .stdout
            .take()
            .into_iter()
            .flat_map(|out| BufReader::new(out).lines())
        {
            output.push_str(&line?);
            output.push('\n');
        }
        Ok::<_, std::io::Error>((child.wait()?, output))
    })();
    let (output, error) = match output {
        Ok((status, output)) if status.success() => (output, None),
        Ok((status, output)) => (output, Some(status.to_string())),
        Err(error) => (String::new(), Some(error.to_string())),
    };
    let mut result = parse(tool, &output);
    let scenes = result["scenes"].as_array().map_or(0, Vec::len);
    let error = error.or_else(|| {
        (scenes != tool.scenes.len())
            .then(|| format!("{scenes} of {} scenes finished", tool.scenes.len()))
    });
    if let Some(error) = &error {
        note(&format!("{} failed: {error}.", tool.name));
    }
    result["error"] = json!(error);
    result
}

/// Reads lines such as `[cube] duration=5: FPS: 1345 FrameTime: 0.743 ms`,
/// which both programs print.
fn parse(tool: &Tool, output: &str) -> Value {
    let scenes: Vec<Value> = output
        .lines()
        .filter_map(|line| {
            let (scene, result) = line.trim().strip_prefix('[')?.split_once(": FPS: ")?;
            let (fps, time) = result.split_once(" FrameTime: ")?;
            let (name, options) = scene.split_once("] ")?;
            Some(json!({
                "scene": name,
                "options": options,
                "fps": fps.trim().parse::<f64>().ok()?,
                "frame_ms": time.trim().trim_end_matches(" ms").parse::<f64>().ok()?,
            }))
        })
        .collect();
    let score = output
        .lines()
        .find_map(|line| line.split_once(" Score: ")?.1.trim().parse::<f64>().ok());
    let device = files::field(output, tool.device, ':');
    json!({
        "tool": tool.name,
        "api": tool.api,
        "software_renderer": device.as_deref().map(is_software),
        "device": device,
        "driver": files::field(output, tool.driver, ':'),
        "score": score,
        "scenes": scenes,
    })
}

fn system_facts() -> Value {
    let field =
        |file: &str, name, separator| files::field(&files::read(Path::new(file))?, name, separator);
    let gpus: Vec<Value> = gpu::find(Path::new("/sys/bus/pci/devices"))
        .iter()
        .map(
            |gpu| json!({ "address": gpu.address, "driver": gpu.driver, "discrete": gpu.discrete }),
        )
        .collect();
    json!({
        "os": field("/etc/os-release", "PRETTY_NAME", '='),
        "kernel": files::read(Path::new("/proc/sys/kernel/osrelease")),
        "cpu": field("/proc/cpuinfo", "model name", ':'),
        "threads": std::thread::available_parallelism().ok().map(std::num::NonZero::get),
        "memory": field("/proc/meminfo", "MemTotal", ':'),
        "gpus": gpus,
        "power_profile": power_profile(),
        "mains_power": mains_power(Path::new("/sys/class/power_supply")),
        "desktop": std::env::var("XDG_CURRENT_DESKTOP").ok(),
        "session": std::env::var("XDG_SESSION_TYPE").ok(),
    })
}

fn power_profile() -> Option<String> {
    let output = Command::new("powerprofilesctl")
        .arg("get")
        .stderr(Stdio::null())
        .output()
        .ok()?;
    let profile = String::from_utf8(output.stdout).ok()?;
    Some(profile.trim().to_owned()).filter(|profile| output.status.success() && !profile.is_empty())
}

/// `None` for a computer that does not tell, such as most desktops.
fn mains_power(supplies: &Path) -> Option<bool> {
    let online: Vec<bool> = fs::read_dir(supplies)
        .ok()?
        .flatten()
        .filter(|supply| files::read(&supply.path().join("type")).as_deref() == Some("Mains"))
        .filter_map(|supply| Some(files::read(&supply.path().join("online"))? == "1"))
        .collect();
    (!online.is_empty()).then(|| online.contains(&true))
}

fn text(result: &Value) -> String {
    let mut output = String::new();
    let show = |value: &Value| value.as_str().unwrap_or("unknown").to_owned();
    let system = &result["system"];
    let _ = writeln!(
        output,
        "{}, Linux {}",
        show(&system["os"]),
        show(&system["kernel"])
    );
    let _ = writeln!(
        output,
        "{}, power profile {}",
        show(&system["cpu"]),
        show(&system["power_profile"])
    );
    for tool in result["results"].as_array().into_iter().flatten() {
        let _ = writeln!(output, "\n{} ({})", show(&tool["tool"]), show(&tool["api"]));
        if let Some(error) = tool["error"].as_str() {
            let _ = writeln!(output, "  Failed: {error}");
        }
        let _ = writeln!(
            output,
            "  {}, driver {}",
            show(&tool["device"]),
            show(&tool["driver"])
        );
        if tool["software_renderer"] == true {
            let _ = writeln!(
                output,
                "  Software renderer: these numbers say nothing about a graphics processor."
            );
        }
        for scene in tool["scenes"].as_array().into_iter().flatten() {
            let _ = writeln!(
                output,
                "  {:<12}{:>8} fps",
                show(&scene["scene"]),
                scene["fps"]
            );
        }
        let _ = writeln!(output, "  {:<12}{:>8}", "Score", tool["score"]);
    }
    output
}

/// Seconds since 1970 as a time in UTC, such as `2026-07-01T12:30:00Z`.
fn timestamp(seconds: u64) -> String {
    // Howard Hinnant's algorithm. It counts years from March, in eras of 400.
    let days = seconds / 86400 + 719_468;
    let (era, day) = (days / 146_097, days % 146_097);
    let year = (day - day / 1460 + day / 36524 - day / 146_096) / 365;
    let day = day - (365 * year + year / 4 - year / 100);
    let month = (5 * day + 2) / 153;
    let date = day - (153 * month + 2) / 5 + 1;
    let month = if month < 10 { month + 3 } else { month - 9 };
    let year = era * 400 + year + u64::from(month <= 2);
    let (hour, minute, second) = (seconds / 3600 % 24, seconds / 60 % 60, seconds % 60);
    format!("{year:04}-{month:02}-{date:02}T{hour:02}:{minute:02}:{second:02}Z")
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn real_output_gives_scenes_and_the_renderer() {
        let vkmark = parse(&TOOLS[0], include_str!("../tests/data/vkmark.txt"));
        let glmark = parse(&TOOLS[1], include_str!("../tests/data/glmark2.txt"));
        for (result, tool) in [(&vkmark, &TOOLS[0]), (&glmark, &TOOLS[1])] {
            assert_eq!(
                result["scenes"].as_array().unwrap().len(),
                tool.scenes.len()
            );
            assert!(result["score"].as_f64().unwrap() > 0.0);
            assert_eq!(result["device"], "llvmpipe (LLVM 22.1.2, 256 bits)");
            assert_eq!(result["software_renderer"], true);
            assert!(result["driver"].is_string());
        }
        assert_eq!(vkmark["scenes"][0]["scene"], "vertex");
    }

    #[test]
    fn output_without_results_is_empty() {
        let result = parse(&TOOLS[0], "Error: no device\n");
        assert!(result["scenes"].as_array().unwrap().is_empty());
        assert_eq!(result["software_renderer"], Value::Null);
    }

    #[test]
    fn times_are_right() {
        assert_eq!(timestamp(0), "1970-01-01T00:00:00Z");
        assert_eq!(timestamp(951_827_696), "2000-02-29T12:34:56Z");
        assert_eq!(timestamp(1_798_761_599), "2026-12-31T23:59:59Z");
    }

    #[test]
    fn mains_power_is_unknown_without_an_adapter() {
        let folder = tempfile::tempdir().unwrap();
        assert_eq!(mains_power(folder.path()), None);
        let adapter = folder.path().join("AC");
        fs::create_dir(&adapter).unwrap();
        fs::write(adapter.join("type"), "Mains\n").unwrap();
        fs::write(adapter.join("online"), "0\n").unwrap();
        assert_eq!(mains_power(folder.path()), Some(false));
    }
}
