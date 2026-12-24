//! Volumes of several channels, on the percent scale of pactl and Plasma.

use nexus_core::{Error, Result};

/// 100 percent. The scale is cubic: the server turns it into a gain.
const NORMAL: f64 = 65536.0;
/// The loudest value a client can set.
const LIMIT: f64 = 1.5;
/// A slider that adds up steps can miss the ends of the range by this much.
const TOLERANCE: f64 = 1e-6;

/// Checks a volume from a client.
pub fn check(volume: f64) -> Result<f64> {
    if (-TOLERANCE..=LIMIT + TOLERANCE).contains(&volume) {
        Ok(volume.clamp(0.0, LIMIT))
    } else {
        Err(Error::InvalidArgument(format!(
            "a volume is between 0 and {LIMIT}, not {volume}"
        )))
    }
}

/// The volume of each channel. The balance between them outlives silence.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Levels {
    raw: Vec<u32>,
    /// Each channel as a part of the loudest one.
    balance: Vec<f64>,
}

impl Levels {
    pub fn new(raw: Vec<u32>) -> Self {
        let loudest = raw.iter().copied().max().unwrap_or(0);
        let balance = if loudest == 0 {
            vec![1.0; raw.len()]
        } else {
            raw.iter()
                .map(|level| f64::from(*level) / f64::from(loudest))
                .collect()
        };
        Self { raw, balance }
    }

    pub fn raw(&self) -> &[u32] {
        &self.raw
    }

    /// The loudest channel, where 1.0 is 100 percent.
    pub fn volume(&self) -> f64 {
        f64::from(self.raw.iter().copied().max().unwrap_or(0)) / NORMAL
    }

    /// Changes the loudest channel to `volume` and keeps the balance.
    pub fn set(&mut self, volume: f64) {
        self.raw = scaled(&self.balance, volume * NORMAL);
    }

    /// Takes over the balance of an earlier state if these levels do not
    /// contradict it. At zero the server no longer knows the balance, and at
    /// low volumes it only knows it roughly.
    pub fn inherit(&mut self, earlier: &Self) {
        let expected = scaled(&earlier.balance, self.volume() * NORMAL);
        let same = expected.len() == self.raw.len()
            && expected
                .iter()
                .zip(&self.raw)
                .all(|(a, b)| a.abs_diff(*b) <= 1);
        if same {
            self.balance.clone_from(&earlier.balance);
        }
    }
}

fn scaled(balance: &[f64], loudest: f64) -> Vec<u32> {
    balance
        .iter()
        // `check` limits the volume, so this fits. A cast saturates anyway.
        .map(|part| (part * loudest).round() as u32)
        .collect()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn rejects_what_is_no_volume() {
        for bad in [f64::NAN, f64::INFINITY, f64::NEG_INFINITY, -0.01, 1.51] {
            assert!(
                matches!(check(bad), Err(Error::InvalidArgument(_))),
                "{bad}"
            );
        }
        assert_eq!(check(-1e-9), Ok(0.0));
        assert_eq!(check(1.5 + 1e-9), Ok(1.5));
        assert_eq!(check(0.42), Ok(0.42));
    }

    #[test]
    fn uses_the_percent_scale() {
        let mut levels = Levels::new(vec![65536, 65536]);
        assert_eq!(levels.volume(), 1.0);
        levels.set(0.5);
        assert_eq!(levels.raw(), [32768, 32768]);
        levels.set(1.5);
        assert_eq!(levels.raw(), [98304, 98304]);
    }

    #[test]
    fn keeps_the_balance() {
        let mut levels = Levels::new(vec![65536, 32768]);
        levels.set(0.5);
        assert_eq!(levels.raw(), [32768, 16384]);
        levels.set(0.0);
        assert_eq!(levels.raw(), [0, 0]);
        // The server reports silence, which has no balance.
        let mut reported = Levels::new(vec![0, 0]);
        reported.inherit(&levels);
        reported.set(1.0);
        assert_eq!(reported.raw(), [65536, 32768]);
    }

    #[test]
    fn accepts_a_new_balance() {
        let earlier = Levels::new(vec![65536, 32768]);
        let mut levels = Levels::new(vec![65536, 65536]);
        levels.inherit(&earlier);
        levels.set(0.5);
        assert_eq!(levels.raw(), [32768, 32768]);
        let mut levels = Levels::new(vec![65536]);
        levels.inherit(&earlier);
        assert_eq!(levels, Levels::new(vec![65536]));
    }

    #[test]
    fn low_volumes_do_not_wear_the_balance_down() {
        let mut levels = Levels::new(vec![65536, 21845]);
        for step in (0..=100).rev().chain(0..=100) {
            levels.set(f64::from(step) / 10_000.0);
            let mut reported = Levels::new(levels.raw().to_vec());
            reported.inherit(&levels);
            levels = reported;
        }
        levels.set(1.0);
        assert_eq!(levels.raw(), [65536, 21845]);
    }

    #[test]
    fn a_stream_without_volume_is_silent() {
        let mut levels = Levels::new(Vec::new());
        levels.set(1.0);
        assert_eq!(levels.volume(), 0.0);
    }
}
