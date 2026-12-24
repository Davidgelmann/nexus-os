//! Asks apt what PackageKit's apt backend does not tell.
//!
//! **Security updates:**
//! Ubuntu publishes a security fix in `<release>-security` and copies it to
//! `<release>-updates`. The backend looks only at the first archive of a
//! version, which is `-updates` with Ubuntu's default sources, and calls the
//! fix a bug fix. `apt-cache policy` lists all archives of all versions.
//!
//! **Downloads:** the backend can report success without having downloaded
//! anything. `apt-get --print-uris install` lists what apt would still have to
//! fetch, with new dependencies. It changes nothing and needs no rights.

use std::collections::{HashMap, HashSet};
use std::ffi::OsString;
use std::os::unix::ffi::OsStringExt;
use std::path::{Path, PathBuf};
use std::process::Stdio;
use std::time::Duration;

use nexus_core::{Error, Result};
use tokio::process::Command;

const TIMEOUT: Duration = Duration::from_secs(60);

/// A package that has an update to `version`.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
pub struct Candidate<'a> {
    pub name: &'a str,
    pub version: &'a str,
    pub architecture: &'a str,
}

/// The candidates that fix a security problem of the installed version.
pub async fn security_updates<'a>(
    apt_cache: &Path,
    candidates: &[Candidate<'a>],
) -> Result<HashSet<Candidate<'a>>> {
    let candidates: Vec<_> = candidates.iter().filter(|c| is_name(c.name)).collect();
    if candidates.is_empty() {
        return Ok(HashSet::new());
    }
    let mut arguments = vec!["policy".to_owned(), "--".to_owned()];
    arguments.extend(candidates.iter().map(|c| qualified(c)));
    let policy = Policy::parse(&run(apt_cache, &arguments).await?);
    Ok(candidates
        .into_iter()
        .filter(|candidate| policy.fixes_security(candidate))
        .copied()
        .collect())
}

/// The archives that apt still has to fetch to install the candidates. Empty
/// means that the installation works without a network.
pub async fn missing_archives(apt_get: &Path, candidates: &[Candidate<'_>]) -> Result<Vec<String>> {
    if let Some(wrong) = candidates
        .iter()
        .find(|c| !is_name(c.name) || c.version.is_empty())
    {
        return Err(Error::Failed(format!(
            "PackageKit named an impossible package: {}",
            wrong.name
        )));
    }
    let mut arguments: Vec<_> = ["-qq", "--print-uris", "install", "--"]
        .map(str::to_owned)
        .into();
    arguments.extend(
        candidates
            .iter()
            .map(|c| format!("{}={}", qualified(c), c.version)),
    );
    let output = run(apt_get, &arguments).await?;
    Ok(output
        .lines()
        .filter_map(archive_uri)
        .filter(|uri| !local_file(uri).is_some_and(|file| file.exists()))
        .map(str::to_owned)
        .collect())
}

/// Takes the address out of `'http://host/a_1_all.deb' a_1_all.deb 26068 ..`.
fn archive_uri(line: &str) -> Option<&str> {
    line.strip_prefix('\'')?
        .split_once('\'')
        .map(|(uri, _)| uri)
}

/// apt uses the archives of a `file:` source where they are, without a copy.
fn local_file(uri: &str) -> Option<PathBuf> {
    let path = uri.strip_prefix("file:")?;
    // "file:/srv" and "file:///srv" are the same.
    let path = path.strip_prefix("//").unwrap_or(path).as_bytes();
    let mut decoded = Vec::with_capacity(path.len());
    let mut rest = path;
    while let Some((&byte, tail)) = rest.split_first() {
        let hex = |digit: &u8| char::from(*digit).to_digit(16);
        if let (b'%', [high, low, after @ ..]) = (byte, tail)
            && let (Some(high), Some(low)) = (hex(high), hex(low))
        {
            decoded.push(u8::try_from(high * 16 + low).ok()?);
            rest = after;
        } else {
            decoded.push(byte);
            rest = tail;
        }
    }
    Some(OsString::from_vec(decoded).into())
}

/// The name as apt wants it, with the architecture where it matters.
fn qualified(candidate: &Candidate) -> String {
    match candidate.architecture {
        "all" | "" => candidate.name.to_owned(),
        architecture => format!("{}:{architecture}", candidate.name),
    }
}

/// Runs a program of apt and returns what it prints.
async fn run(program: &Path, arguments: &[String]) -> Result<String> {
    let child = Command::new(program)
        .args(arguments)
        // The labels in the output are translated otherwise.
        .env("LC_ALL", "C")
        .stdin(Stdio::null())
        .kill_on_drop(true)
        .output();
    let failed = |reason: String| Error::Failed(format!("{}: {reason}", program.display()));
    let output = tokio::time::timeout(TIMEOUT, child)
        .await
        .map_err(|_| failed("no answer".into()))?
        .map_err(|error| failed(error.to_string()))?;
    if !output.status.success() {
        let reason = String::from_utf8_lossy(&output.stderr);
        return Err(failed(reason.trim().to_owned()));
    }
    Ok(String::from_utf8_lossy(&output.stdout).into_owned())
}

/// Debian's rule for package names. It also keeps options out of the arguments.
fn is_name(name: &str) -> bool {
    name.starts_with(|c: char| c.is_ascii_alphanumeric())
        && name
            .chars()
            .all(|c| c.is_ascii_alphanumeric() || "+-.".contains(c))
}

#[derive(Debug, Default)]
struct Version {
    version: String,
    installed: bool,
    security: bool,
}

/// The version tables of `apt-cache policy`, newest version first.
#[derive(Debug, Default)]
struct Policy(HashMap<String, Vec<Version>>);

impl Policy {
    fn parse(text: &str) -> Self {
        let mut packages: HashMap<String, Vec<Version>> = HashMap::new();
        let mut current = String::new();
        for line in text.lines() {
            if !line.starts_with(' ') {
                // "name:" or, for a foreign architecture, "name:i386:"
                current = line.trim_end_matches(':').to_owned();
                continue;
            }
            let versions = packages.entry(current.clone()).or_default();
            // A version follows five characters, its archives are further right.
            let version_line = line
                .strip_prefix("     ")
                .map(|rest| (rest, false))
                .or_else(|| line.strip_prefix(" *** ").map(|rest| (rest, true)))
                .filter(|(rest, _)| !rest.starts_with(' '));
            if let Some((rest, installed)) = version_line {
                versions.push(Version {
                    version: rest.split(' ').next().unwrap_or_default().to_owned(),
                    installed,
                    security: false,
                });
            } else if let Some(version) = versions.last_mut() {
                // "500 http://host/ubuntu resolute-security/main amd64 Packages"
                let suite = line
                    .split_whitespace()
                    .nth(2)
                    .and_then(|archive| archive.split('/').next());
                version.security |= suite.is_some_and(|suite| suite.ends_with("-security"));
            }
        }
        Self(packages)
    }

    /// True if any version that is newer than the installed one, up to the
    /// candidate, is a security update. A later bug fix update includes the
    /// security fix, so the candidate itself need not be one.
    fn fixes_security(&self, candidate: &Candidate) -> bool {
        let foreign = format!("{}:{}", candidate.name, candidate.architecture);
        let Some(versions) = self
            .0
            .get(&foreign)
            .or_else(|| self.0.get(candidate.name))
            .filter(|versions| versions.iter().any(|version| version.installed))
        else {
            return false;
        };
        versions
            .iter()
            .skip_while(|version| version.version != candidate.version)
            .take_while(|version| !version.installed)
            .any(|version| version.security)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    // Output of apt-cache 3.2 on Ubuntu 26.04, with the versions of the last
    // three packages changed.
    const OUTPUT: &str = "\
tar:
  Installed: 1.35+dfsg-4ubuntu0.4
  Candidate: 1.35+dfsg-4ubuntu0.5
  Version table:
     1.35+dfsg-4ubuntu0.5 500
        500 http://archive.ubuntu.com/ubuntu resolute-updates/main amd64 Packages
        500 http://security.ubuntu.com/ubuntu resolute-security/main amd64 Packages
 *** 1.35+dfsg-4ubuntu0.4 100
        100 /var/lib/dpkg/status
apt:
  Installed: 3.2.1ubuntu0.1
  Candidate: 3.2.2ubuntu0.1
  Version table:
     3.2.2ubuntu0.1 500 (phased 40%)
        500 http://archive.ubuntu.com/ubuntu resolute-updates/main amd64 Packages
 *** 3.2.1ubuntu0.1 100
        500 http://security.ubuntu.com/ubuntu resolute-security/main amd64 Packages
        100 /var/lib/dpkg/status
superseded:
  Installed: 1.0
  Candidate: 1.2
  Version table:
     1.2 500
        500 http://archive.ubuntu.com/ubuntu resolute-updates/main amd64 Packages
     1.1 500
        500 http://security.ubuntu.com/ubuntu resolute-security/main amd64 Packages
 *** 1.0 100
        100 /var/lib/dpkg/status
libfoo:i386:
  Installed: 1.0
  Candidate: 1.1
  Version table:
     1.1 1001
       1001 http://security.ubuntu.com/ubuntu resolute-security/main i386 Packages
 *** 1.0 100
        100 /var/lib/dpkg/status
absent:
  Installed: (none)
  Candidate: 1.1
  Version table:
     1.1 500
        500 http://security.ubuntu.com/ubuntu resolute-security/main amd64 Packages
";

    fn candidate<'a>(name: &'a str, version: &'a str, architecture: &'a str) -> Candidate<'a> {
        Candidate {
            name,
            version,
            architecture,
        }
    }

    #[test]
    fn finds_security_fixes_behind_other_archives() {
        let policy = Policy::parse(OUTPUT);
        let fixes = |name, version, arch| policy.fixes_security(&candidate(name, version, arch));
        assert!(fixes("tar", "1.35+dfsg-4ubuntu0.5", "amd64"));
        assert!(fixes("superseded", "1.2", "all"));
        assert!(fixes("libfoo", "1.1", "i386"));
        assert!(
            !fixes("apt", "3.2.2ubuntu0.1", "amd64"),
            "the fix is already installed"
        );
        assert!(!fixes("absent", "1.1", "amd64"));
        assert!(!fixes("unknown", "1", "amd64"));
    }

    #[test]
    fn rejects_options_as_names() {
        assert!(is_name("g++-14") && is_name("libstdc++6"));
        assert!(!is_name("-o") && !is_name("") && !is_name("a b"));
    }

    #[test]
    fn reads_what_is_left_to_fetch() {
        // Printed by apt-get 3.2 on Ubuntu 26.04.
        let line = "'http://archive.ubuntu.com/ubuntu/pool/main/h/hello/\
                    hello_2.10-5build1_amd64.deb' hello_2.10-5build1_amd64.deb 26068 MD5Sum:9c61";
        let uri = "http://archive.ubuntu.com/ubuntu/pool/main/h/hello/hello_2.10-5build1_amd64.deb";
        assert_eq!(archive_uri(line), Some(uri));
        assert_eq!(archive_uri("Reading package lists..."), None);
        assert_eq!(local_file(uri), None);
        let file = |uri| local_file(uri).unwrap();
        assert_eq!(file("file:/srv/a%3a1.deb"), Path::new("/srv/a:1.deb"));
        assert_eq!(file("file:///srv/100%.deb"), Path::new("/srv/100%.deb"));
    }

    #[tokio::test]
    async fn names_the_missing_program() {
        let error = security_updates(
            Path::new("/nonexistent/apt-cache"),
            &[candidate("tar", "1", "amd64")],
        )
        .await
        .unwrap_err();
        assert!(error.message().contains("/nonexistent/apt-cache"));
    }
}
