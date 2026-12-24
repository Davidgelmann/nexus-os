//! What is stored about a snapshot, and the IDs.

use std::fmt;

use nexus_core::{Error, Result};
use serde_json::{Value, json};

/// Long enough for a sentence, short enough for a menu.
const MAX_DESCRIPTION: usize = 200;

/// Why a snapshot exists.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Kind {
    Manual,
    Update,
    BeforeRestore,
}

impl Kind {
    pub fn as_str(self) -> &'static str {
        match self {
            Self::Manual => "manual",
            Self::Update => "update",
            Self::BeforeRestore => "before-restore",
        }
    }

    fn parse(text: &str) -> Option<Self> {
        [Self::Manual, Self::Update, Self::BeforeRestore]
            .into_iter()
            .find(|kind| kind.as_str() == text)
    }
}

/// The name of a snapshot: its time in UTC, for example `20261223-231501`, with
/// a number behind it when there are several in one second.
///
/// An ID becomes part of paths and of the GRUB menu, so this type is the only
/// way to get one from outside and nothing else passes.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Id(String);

impl Id {
    pub fn parse(text: &str) -> Result<Self> {
        let digits = |part: &str, length: std::ops::RangeInclusive<usize>| {
            length.contains(&part.len()) && part.bytes().all(|byte| byte.is_ascii_digit())
        };
        let mut parts = text.split('-');
        let valid = parts.next().is_some_and(|part| digits(part, 8..=8))
            && parts.next().is_some_and(|part| digits(part, 6..=6))
            && parts.next().is_none_or(|part| digits(part, 1..=3))
            && parts.next().is_none();
        if valid {
            Ok(Self(text.to_owned()))
        } else {
            Err(Error::InvalidArgument("this is not a snapshot ID".into()))
        }
    }

    /// The next ID for a time. `taken` are the present ones.
    pub fn new(time: i64, taken: &[Self]) -> Result<Self> {
        let (year, month, day, seconds) = civil(time);
        let (hour, minute, second) = (seconds / 3600, seconds / 60 % 60, seconds % 60);
        let base = format!("{year:04}{month:02}{day:02}-{hour:02}{minute:02}{second:02}");
        // Above the highest, because a gap would sort a new one before others.
        let last = taken
            .iter()
            .filter_map(|id| match id.0.strip_prefix(&base)? {
                "" => Some(1),
                number => number.strip_prefix('-')?.parse::<u32>().ok(),
            })
            .max();
        match last {
            None => Ok(Self(base)),
            Some(last) if last < 999 => Ok(Self(format!("{base}-{}", last + 1))),
            Some(_) => Err(Error::Failed("too many snapshots in one second".into())),
        }
    }

    /// Sorts the IDs of one second in the order in which they were made.
    pub fn sort_key(&self) -> (usize, &str) {
        (self.0.len(), &self.0)
    }

    pub fn as_str(&self) -> &str {
        &self.0
    }
}

impl fmt::Display for Id {
    fn fmt(&self, formatter: &mut fmt::Formatter<'_>) -> fmt::Result {
        formatter.write_str(&self.0)
    }
}

/// `2026-12-23 23:15 UTC`
pub fn display_time(time: i64) -> String {
    let (year, month, day, seconds) = civil(time);
    let (hour, minute) = (seconds / 3600, seconds / 60 % 60);
    format!("{year:04}-{month:02}-{day:02} {hour:02}:{minute:02} UTC")
}

/// Year, month, day and second of the day in UTC. This is the well-known
/// `civil_from_days` algorithm by Howard Hinnant.
fn civil(time: i64) -> (i64, i64, i64, i64) {
    let days = time.div_euclid(86_400) + 719_468;
    let era = days.div_euclid(146_097);
    let day_of_era = days.rem_euclid(146_097);
    let year_of_era =
        (day_of_era - day_of_era / 1460 + day_of_era / 36_524 - day_of_era / 146_096) / 365;
    let day_of_year = day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
    let shifted_month = (5 * day_of_year + 2) / 153;
    let day = day_of_year - (153 * shifted_month + 2) / 5 + 1;
    let month = if shifted_month < 10 {
        shifted_month + 3
    } else {
        shifted_month - 9
    };
    let year = year_of_era + era * 400 + i64::from(month <= 2);
    (year, month, day, time.rem_euclid(86_400))
}

/// Refuses text that could disturb a list, a log or a menu.
pub fn check_description(text: &str) -> Result<()> {
    if text.chars().count() > MAX_DESCRIPTION {
        return Err(Error::InvalidArgument(format!(
            "the description is longer than {MAX_DESCRIPTION} characters"
        )));
    }
    if text.chars().any(char::is_control) {
        return Err(Error::InvalidArgument(
            "the description contains control characters".into(),
        ));
    }
    Ok(())
}

/// How a `before-restore` snapshot came to be.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Restore {
    /// The snapshot that was chosen.
    pub from: Id,
    /// Btrfs UUID of the system that was replaced. Only when the subvolume in
    /// this place has it, the exchange has happened.
    pub replaced: String,
    /// The start of the computer during which it was requested.
    pub boot: String,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Snapshot {
    pub id: Id,
    pub created: i64,
    pub kind: Kind,
    pub description: String,
    /// The kernel that ran when the snapshot was made.
    pub kernel: String,
    pub restore: Option<Restore>,
}

impl Snapshot {
    pub fn to_json(&self) -> String {
        let mut value = json!({
            "version": 1,
            "created": self.created,
            "kind": self.kind.as_str(),
            "description": self.description,
            "kernel": self.kernel,
        });
        if let Some(restore) = &self.restore {
            value["restore"] = json!({
                "from": restore.from.as_str(),
                "replaced": restore.replaced,
                "boot": restore.boot,
            });
        }
        format!("{value:#}\n")
    }

    pub fn from_json(id: Id, text: &str) -> Option<Self> {
        let value: Value = serde_json::from_str(text).ok()?;
        let text = |value: &Value, key: &str| Some(value.get(key)?.as_str()?.to_owned());
        let restore = match value.get("restore") {
            Some(restore) => Some(Restore {
                from: Id::parse(&text(restore, "from")?).ok()?,
                replaced: text(restore, "replaced")?,
                boot: text(restore, "boot")?,
            }),
            None => None,
        };
        Some(Self {
            id,
            created: value.get("created")?.as_i64()?,
            kind: Kind::parse(value.get("kind")?.as_str()?)?,
            description: text(&value, "description")?,
            kernel: text(&value, "kernel")?,
            restore,
        })
    }

    /// Stands in for lost metadata. The snapshot must stay visible, because it
    /// uses space and may be the one that is needed.
    pub fn unknown(id: Id, created: i64) -> Self {
        Self {
            id,
            created,
            kind: Kind::Manual,
            description: String::new(),
            kernel: String::new(),
            restore: None,
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn ids_have_one_form() {
        for good in [
            "20261223-231501",
            "20261223-231501-2",
            "20261223-231501-999",
        ] {
            assert_eq!(Id::parse(good).unwrap().as_str(), good);
        }
        for bad in [
            "",
            "..",
            "../@",
            "20261223-231501/..",
            "20261223",
            "20261223-231501-",
            "20261223-231501-1000",
            "20261223-231501-1-1",
            "20261223-23150a",
            "20261223-231501\n",
            "２0261223-231501",
        ] {
            assert!(Id::parse(bad).is_err(), "{bad:?}");
        }
    }

    #[test]
    fn times_become_dates() {
        let id = |time| Id::new(time, &[]).unwrap().to_string();
        assert_eq!(id(0), "19700101-000000");
        assert_eq!(id(951_782_400), "20000229-000000");
        assert_eq!(id(1_798_067_701), "20261223-231501");
        assert_eq!(display_time(1_798_067_701), "2026-12-23 23:15 UTC");
    }

    #[test]
    fn ids_do_not_repeat() {
        let taken =
            |ids: &[&str]| -> Vec<Id> { ids.iter().map(|id| Id::parse(id).unwrap()).collect() };
        let next = |ids: &[&str]| Id::new(0, &taken(ids)).map(|id| id.to_string());
        assert_eq!(
            next(&["19700101-000000", "20261223-231501"]).unwrap(),
            "19700101-000000-2"
        );
        assert_eq!(
            next(&["19700101-000000-9", "19700101-000000"]).unwrap(),
            "19700101-000000-10"
        );
        assert!(next(&["19700101-000000-999"]).is_err());
        let ids = taken(&["19700101-000000-9", "19700101-000000-10"]);
        assert!(ids[0].sort_key() < ids[1].sort_key());
    }

    #[test]
    fn metadata_survives_a_round_trip() {
        let id = Id::parse("20261223-231501").unwrap();
        let snapshot = Snapshot {
            id: id.clone(),
            created: 1_798_067_701,
            kind: Kind::BeforeRestore,
            description: "Größe \"x\"".into(),
            kernel: "7.0.0-56-generic".into(),
            restore: Some(Restore {
                from: id.clone(),
                replaced: "a".into(),
                boot: "b".into(),
            }),
        };
        assert_eq!(
            Snapshot::from_json(id.clone(), &snapshot.to_json()),
            Some(snapshot)
        );
        assert_eq!(Snapshot::from_json(id.clone(), "{}"), None);
        assert_eq!(Snapshot::from_json(id, "cut o"), None);
    }

    #[test]
    fn descriptions_are_limited() {
        assert!(check_description("Before the driver – test 1").is_ok());
        assert!(check_description("a\nb").is_err());
        assert!(check_description(&"ä".repeat(200)).is_ok());
        assert!(check_description(&"ä".repeat(201)).is_err());
    }
}
