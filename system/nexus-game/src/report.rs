//! Reads the CSV logs of MangoHud and judges their frame times.

use std::fmt::Write;
use std::fs;
use std::path::Path;

use serde_json::{Value, json};

const HEADER: &str = "os,cpu,gpu,ram,kernel,driver,cpuscheduler";
/// Frames before a frame that say what is usual at that point of the game.
const WINDOW: usize = 30;

#[derive(Debug, Default)]
struct System {
    os: String,
    cpu: String,
    gpu: String,
    kernel: String,
    driver: String,
}

#[derive(Debug, PartialEq)]
struct Statistics {
    frames: usize,
    seconds: f64,
    average_fps: f64,
    /// `None` below 100 frames, where 1 % is less than one frame.
    low_1_fps: Option<f64>,
    /// `None` below 1000 frames.
    low_01_fps: Option<f64>,
    median_ms: f64,
    percentile_99_ms: f64,
    longest_ms: f64,
    stutters: usize,
}

#[derive(Debug)]
pub struct Report {
    file: String,
    system: System,
    statistics: Statistics,
}

/// True for the names of Mesa's and Google's renderers for the processor.
pub fn is_software(gpu: &str) -> bool {
    let gpu = gpu.to_lowercase();
    ["llvmpipe", "lavapipe", "softpipe", "swiftshader", "swrast"]
        .iter()
        .any(|name| gpu.contains(name))
}

/// Reads a log without its first `skip` seconds.
pub fn read(file: &Path, skip: f64) -> Result<Report, String> {
    let name = file.display();
    let bytes = fs::read(file).map_err(|error| format!("{name}: {error}."))?;
    let (system, times) =
        parse(&String::from_utf8_lossy(&bytes)).map_err(|error| format!("{name}: {error}"))?;
    let mut passed = 0.0;
    let times: Vec<f64> = times
        .into_iter()
        .skip_while(|time| {
            let skipped = passed < skip * 1000.0;
            passed += time;
            skipped
        })
        .collect();
    let statistics =
        statistics(&times).ok_or_else(|| format!("{name}: No frames after {skip} seconds."))?;
    Ok(Report {
        file: name.to_string(),
        system,
        statistics,
    })
}

/// The system and the time of every frame in milliseconds.
fn parse(text: &str) -> Result<(System, Vec<f64>), String> {
    let mut lines = text.lines();
    if lines.next().map(str::trim_end) != Some(HEADER) {
        return Err("This is not a log of MangoHud.".to_owned());
    }
    let system = parse_system(lines.next().unwrap_or_default())?;
    let columns: Vec<&str> = lines.next().unwrap_or_default().split(',').collect();
    let column = |name: &str| {
        columns
            .iter()
            .position(|column| column.trim() == name)
            .ok_or_else(|| format!("The log has no column {name}."))
    };
    let (time, elapsed) = (column("frametime")?, column("elapsed")?);

    let mut rows: Vec<(usize, &str)> = lines.enumerate().collect();
    // A game that was killed can leave half a line.
    if !text.ends_with('\n') {
        rows.pop();
    }
    let mut times = Vec::with_capacity(rows.len());
    let mut clock = Vec::with_capacity(rows.len());
    for (index, row) in rows {
        let values: Vec<&str> = row.split(',').collect();
        let number = |column: usize| {
            values
                .get(column)
                .and_then(|value| value.trim().parse::<f64>().ok())
                .filter(|value| value.is_finite() && *value >= 0.0)
                .ok_or_else(|| format!("Line {} is damaged.", index + 4))
        };
        times.push(number(time)?);
        clock.push(number(elapsed)?);
    }
    // With log_interval, MangoHud writes only some frames. Their slowest 1 %
    // says nothing about the game.
    if let [first, .., last] = clock[..] {
        let written: f64 = times.iter().skip(1).sum();
        if written < 0.9 * (last - first) / 1e6 {
            return Err(
                "The log does not contain every frame. Record it with log_interval=0.".to_owned(),
            );
        }
    }
    Ok((system, times))
}

/// MangoHud does not quote, and names such as "llvmpipe (LLVM 22.1.2, 256
/// bits)" contain commas. Only the name of the graphics processor does so.
fn parse_system(line: &str) -> Result<System, String> {
    let values: Vec<&str> = line.trim_end().split(',').collect();
    let [os, cpu, gpu @ .., _ram, kernel, driver, _scheduler] = &values[..] else {
        return Err("The log does not describe the system.".to_owned());
    };
    Ok(System {
        os: (*os).to_owned(),
        cpu: (*cpu).to_owned(),
        gpu: gpu.join(","),
        kernel: (*kernel).to_owned(),
        driver: (*driver).to_owned(),
    })
}

fn statistics(times: &[f64]) -> Option<Statistics> {
    let total: f64 = times.iter().sum();
    if total <= 0.0 {
        return None;
    }
    let mut sorted = times.to_vec();
    sorted.sort_by(f64::total_cmp);
    let count = sorted.len();
    // The frames per second during the slowest frames, one of `part`.
    let low = |part: usize| {
        let slowest = count.div_ceil(part);
        (count >= part)
            .then(|| slowest as f64 * 1000.0 / sorted[count - slowest..].iter().sum::<f64>())
    };
    Some(Statistics {
        frames: count,
        seconds: total / 1000.0,
        average_fps: count as f64 * 1000.0 / total,
        low_1_fps: low(100),
        low_01_fps: low(1000),
        median_ms: median(&sorted),
        percentile_99_ms: sorted[(count * 99).div_ceil(100) - 1],
        longest_ms: sorted[count - 1],
        stutters: stutters(times),
    })
}

fn median(sorted: &[f64]) -> f64 {
    let middle = sorted.len() / 2;
    if sorted.len() % 2 == 1 {
        sorted[middle]
    } else {
        f64::midpoint(sorted[middle - 1], sorted[middle])
    }
}

/// Frames that took 1.5 times the median of the 30 frames before, and at least
/// 4 ms longer. With vertical sync that is one missed picture up to 240 Hz.
fn stutters(times: &[f64]) -> usize {
    times
        .windows(WINDOW + 1)
        .filter(|window| {
            let mut before = window[..WINDOW].to_vec();
            before.sort_by(f64::total_cmp);
            let usual = median(&before);
            window[WINDOW] >= 1.5 * usual && window[WINDOW] >= usual + 4.0
        })
        .count()
}

/// The difference between the highest and the lowest average, in percent of
/// their mean.
fn spread(reports: &[Report]) -> Option<f64> {
    let averages = || reports.iter().map(|report| report.statistics.average_fps);
    let mean = averages().sum::<f64>() / reports.len() as f64;
    let range = averages().fold(f64::MIN, f64::max) - averages().fold(f64::MAX, f64::min);
    (reports.len() > 1).then(|| range / mean * 100.0)
}

struct Row {
    name: &'static str,
    key: &'static str,
    unit: &'static str,
    value: fn(&Statistics) -> Option<f64>,
}

const ROWS: [Row; 8] = [
    Row {
        name: "Duration",
        key: "duration_s",
        unit: "s",
        value: |s| Some(s.seconds),
    },
    Row {
        name: "Average",
        key: "average_fps",
        unit: "fps",
        value: |s| Some(s.average_fps),
    },
    Row {
        name: "1 % low",
        key: "low_1_percent_fps",
        unit: "fps",
        value: |s| s.low_1_fps,
    },
    Row {
        name: "0.1 % low",
        key: "low_0_1_percent_fps",
        unit: "fps",
        value: |s| s.low_01_fps,
    },
    Row {
        name: "Median",
        key: "median_ms",
        unit: "ms",
        value: |s| Some(s.median_ms),
    },
    Row {
        name: "99th percentile",
        key: "percentile_99_ms",
        unit: "ms",
        value: |s| Some(s.percentile_99_ms),
    },
    Row {
        name: "Longest frame",
        key: "longest_ms",
        unit: "ms",
        value: |s| Some(s.longest_ms),
    },
    Row {
        name: "Stutters",
        key: "stutters",
        unit: "",
        value: |s| Some(s.stutters as f64),
    },
];

impl Row {
    fn show(&self, statistics: &Statistics) -> String {
        match (self.value)(statistics) {
            None => "too short".to_owned(),
            Some(value) if self.unit.is_empty() => format!("{value}"),
            Some(value) => format!("{value:.2} {}", self.unit),
        }
    }
}

fn describe(output: &mut String, report: &Report) {
    let system = &report.system;
    let driver = if system.driver.is_empty() {
        "driver not logged"
    } else {
        &system.driver
    };
    let _ = writeln!(output, "{}", report.file);
    let _ = writeln!(output, "  {}, {driver}", system.gpu);
    let _ = writeln!(
        output,
        "  {}, {}, Linux {}",
        system.cpu, system.os, system.kernel
    );
    if is_software(&system.gpu) {
        let _ = writeln!(
            output,
            "  Software renderer: these numbers say nothing about a graphics processor."
        );
    }
}

pub fn text(reports: &[Report]) -> String {
    let mut output = String::new();
    for report in reports {
        describe(&mut output, report);
        let _ = writeln!(output, "  {:<16}{:>12}", "Frames", report.statistics.frames);
        for row in &ROWS {
            let _ = writeln!(
                output,
                "  {:<16}{:>12}",
                row.name,
                row.show(&report.statistics)
            );
        }
        output.push('\n');
    }
    if let Some(spread) = spread(reports) {
        let _ = writeln!(output, "The averages differ by {spread:.1} %.");
    }
    output
}

pub fn compare_text(a: &Report, b: &Report) -> String {
    let mut output = String::new();
    for (name, report) in [("A: ", a), ("B: ", b)] {
        output.push_str(name);
        describe(&mut output, report);
    }
    let _ = writeln!(output, "\n{:<16}{:>12}{:>12}{:>10}", "", "A", "B", "B to A");
    for row in &ROWS {
        let difference = difference(row, a, b)
            .map(|percent| format!("{percent:+.1} %"))
            .unwrap_or_default();
        let _ = writeln!(
            output,
            "{:<16}{:>12}{:>12}{difference:>10}",
            row.name,
            row.show(&a.statistics),
            row.show(&b.statistics),
        );
    }
    output
}

fn difference(row: &Row, a: &Report, b: &Report) -> Option<f64> {
    let (a, b) = ((row.value)(&a.statistics)?, (row.value)(&b.statistics)?);
    (a > 0.0).then(|| (b - a) / a * 100.0)
}

fn round(value: f64) -> f64 {
    (value * 1000.0).round() / 1000.0
}

fn report_json(report: &Report) -> Value {
    let system = &report.system;
    let mut value = json!({
        "file": report.file,
        "os": system.os,
        "cpu": system.cpu,
        "gpu": system.gpu,
        "driver": system.driver,
        "kernel": system.kernel,
        "software_renderer": is_software(&system.gpu),
        "frames": report.statistics.frames,
    });
    for row in &ROWS {
        value[row.key] = json!((row.value)(&report.statistics).map(round));
    }
    value["stutters"] = json!(report.statistics.stutters);
    value
}

pub fn json(reports: &[Report]) -> Value {
    json!({
        "reports": reports.iter().map(report_json).collect::<Vec<_>>(),
        "spread_percent": spread(reports).map(round),
    })
}

pub fn compare_json(a: &Report, b: &Report) -> Value {
    let differences: serde_json::Map<String, Value> = ROWS
        .iter()
        .map(|row| (row.key.to_owned(), json!(difference(row, a, b).map(round))))
        .collect();
    json!({ "a": report_json(a), "b": report_json(b), "difference_percent": differences })
}

pub fn pretty(value: &Value) -> String {
    format!("{value:#}\n")
}

#[cfg(test)]
mod tests {
    use super::*;

    /// Recorded with `nexus-game run --record`, see tests/data/README.md.
    const VKMARK: &str = include_str!("../tests/data/vkmark.csv");
    const GLMARK: &str = include_str!("../tests/data/glmark2.csv");

    fn log(rows: &str) -> String {
        format!("{HEADER}\nOS,CPU,GPU,1,7.0,,\nfps,frametime,elapsed\n{rows}")
    }

    #[test]
    fn a_real_log_has_its_system_and_every_frame() {
        for text in [VKMARK, GLMARK] {
            let (system, times) = parse(text).unwrap();
            assert_eq!(system.gpu, "llvmpipe (LLVM 22.1.2, 256 bits)");
            assert_eq!(system.os, "Ubuntu 26.04.1 LTS");
            assert!(system.kernel.starts_with("6."));
            assert!(is_software(&system.gpu));
            assert_eq!(times.len(), text.lines().count() - 3);

            // MangoHud's own clock and frame rates must agree with the result.
            let last = text.lines().last().unwrap();
            let clock: f64 = last.rsplit(',').next().unwrap().parse().unwrap();
            let statistics = statistics(&times).unwrap();
            assert!((statistics.seconds - clock / 1e9).abs() < 0.05);
            assert!(statistics.low_1_fps.unwrap() < statistics.average_fps);
            assert!(statistics.percentile_99_ms > statistics.median_ms);
        }
    }

    #[test]
    fn the_numbers_follow_their_definitions() {
        // 990 frames of 10 ms, then 9 of 20 ms and one of 100 ms.
        let mut times = vec![10.0; 990];
        times.extend([20.0; 9]);
        times.push(100.0);
        let result = statistics(&times).unwrap();
        assert_eq!(result.frames, 1000);
        assert!((result.seconds - 10.18).abs() < 1e-9);
        assert!((result.average_fps - 1000.0 / 10.18).abs() < 1e-9);
        assert!((result.low_1_fps.unwrap() - 10_000.0 / 280.0).abs() < 1e-9);
        assert!((result.low_01_fps.unwrap() - 10.0).abs() < 1e-9);
        assert!((result.median_ms - 10.0).abs() < 1e-9);
        assert!((result.percentile_99_ms - 10.0).abs() < 1e-9);
        assert_eq!(result.stutters, 10);
    }

    #[test]
    fn short_logs_have_no_lows() {
        let result = statistics(&[10.0; 99]).unwrap();
        assert_eq!((result.low_1_fps, result.low_01_fps), (None, None));
        assert!(statistics(&[10.0; 999]).unwrap().low_01_fps.is_none());
        assert!(statistics(&[]).is_none());
    }

    #[test]
    fn a_lower_frame_rate_is_not_a_stutter() {
        let mut times = vec![5.0; 100];
        times.extend([7.0; 100]);
        assert_eq!(statistics(&times).unwrap().stutters, 0);
        // One missed picture at 60 Hz.
        times = vec![16.7; 100];
        times[50] = 33.3;
        assert_eq!(statistics(&times).unwrap().stutters, 1);
    }

    #[test]
    fn half_a_last_line_is_left_out_and_other_damage_is_an_error() {
        let rows = "100,10,10000000\n100,10,20000000\n1";
        assert_eq!(parse(&log(rows)).unwrap().1.len(), 2);
        let error = parse(&log("100,10,10000000\n100\n100,10,30000000\n")).unwrap_err();
        assert_eq!(error, "Line 5 is damaged.");
        assert!(parse("time,value\n1,2\n").is_err());
        assert!(parse("").is_err());
    }

    #[test]
    fn a_log_with_only_some_frames_is_an_error() {
        let error = parse(&log(
            "100,10,10000000\n100,10,110000000\n100,10,210000000\n",
        ));
        assert!(error.unwrap_err().contains("log_interval=0"));
    }

    #[test]
    fn a_comparison_shows_the_difference() {
        let folder = tempfile::tempdir().unwrap();
        let write = |name: &str, time: u32| {
            let rows: String = (1..=200)
                .map(|frame| format!("0,{time},{}\n", frame * time * 1_000_000))
                .collect();
            let file = folder.path().join(name);
            fs::write(&file, log(&rows)).unwrap();
            file
        };
        let (a, b) = (write("a", 20), write("b", 10));
        let whole = [read(&a, 0.0).unwrap(), read(&b, 0.0).unwrap()];
        let difference = &compare_json(&whole[0], &whole[1])["difference_percent"];
        assert_eq!(difference["average_fps"], 100.0);
        assert_eq!(difference["median_ms"], -50.0);
        assert_eq!(difference["low_0_1_percent_fps"], Value::Null);
        assert!(compare_text(&whole[0], &whole[1]).contains("+100.0 %"));
        assert!(text(&whole).ends_with("The averages differ by 66.7 %.\n"));
        assert_eq!(read(&a, 1.0).unwrap().statistics.frames, 150);
        assert!(read(&a, 4.0).unwrap_err().contains("No frames"));
    }
}
