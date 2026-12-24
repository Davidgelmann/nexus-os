//! `/etc/nexus/recovery.conf`: `Key=value` lines and `#` comments.

/// A mistake in the file must not stop an update from being protected, so bad
/// lines are logged and the default stays.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Config {
    /// How many `update` snapshots stay.
    pub keep_updates: usize,
    /// Below this much free space only the newest `update` snapshot stays.
    pub min_free_mib: u64,
    /// An update can start dpkg several times. Within this many seconds these
    /// starts share one snapshot.
    pub update_interval: u64,
}

impl Default for Config {
    fn default() -> Self {
        Self {
            keep_updates: 5,
            min_free_mib: 5120,
            update_interval: 300,
        }
    }
}

impl Config {
    pub fn parse(text: &str) -> Self {
        let mut config = Self::default();
        for line in text.lines().map(str::trim) {
            if line.is_empty() || line.starts_with('#') {
                continue;
            }
            let (key, value) = line.split_once('=').unwrap_or((line, ""));
            let Ok(number) = value.trim().parse::<u32>() else {
                tracing::warn!(line, "ignoring a setting without a valid number");
                continue;
            };
            match key.trim() {
                // With none, the snapshot just made for an update would go.
                "KeepUpdateSnapshots" if number > 0 => config.keep_updates = number as usize,
                "MinFreeMiB" => config.min_free_mib = number.into(),
                "UpdateIntervalSeconds" => config.update_interval = number.into(),
                _ => tracing::warn!(line, "ignoring an unknown or invalid setting"),
            }
        }
        config
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reads_values_and_keeps_defaults_for_bad_ones() {
        let text =
            "# comment\nKeepUpdateSnapshots = 3\nMinFreeMiB=x\nUpdateIntervalSeconds=0\nOther=1";
        assert_eq!(
            Config::parse(text),
            Config {
                keep_updates: 3,
                update_interval: 0,
                ..Config::default()
            }
        );
        assert_eq!(Config::parse("KeepUpdateSnapshots=0"), Config::default());
    }

    #[test]
    fn the_shipped_file_states_the_defaults() {
        let text = include_str!("../data/recovery.conf").replace("#Keep", "Keep");
        let text = text.replace("#Min", "Min").replace("#Update", "Update");
        assert_eq!(Config::parse(&text), Config::default());
        assert_eq!(text.lines().filter(|line| line.contains('=')).count(), 3);
    }
}
