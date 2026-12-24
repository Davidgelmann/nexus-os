//! Runs the service against real repositories and installations in temporary
//! folders.

// Helpers outside of test functions need these too.
#![allow(clippy::unwrap_used, clippy::expect_used, clippy::panic)]

mod common;

use std::fs;
use std::io::{BufRead, BufReader};
use std::net::TcpListener;
use std::process::Stdio;

use common::{App, HELLO, OTHER, error_name, isolated, string, strings};
use futures_util::StreamExt;
use nexus_core::bus::{ROOT_PATH, SERVICE};
use nexus_core::testing::{Process, assert_contract, eventually};
use nexus_flatpak::{Location, Options};

const XML: &str = include_str!("../../interfaces/io.github.davidgelmann.Nexus1.Flatpak.xml");

#[test]
fn offers_the_contract() {
    isolated("offers_the_contract", async |world| {
        let client = world.start().await;
        let path = format!("{ROOT_PATH}/Flatpak");
        assert_contract(&client.connection, SERVICE, &path, XML).await;
        assert!(client.installed().await.is_empty());
        assert!(client.remotes().await.is_empty());
        assert!(client.updates().await.is_empty());
        assert!(client.flatpak.jobs().await.unwrap().is_empty());
        // Nothing to fetch is no failure.
        client.succeeds(client.flatpak.refresh().await).await;
        assert!(client.flatpak.search("", 10).await.unwrap().is_empty());
    });
}

#[test]
fn installs_updates_and_removes() {
    isolated("installs_updates_and_removes", async |world| {
        world.standard();
        let client = world.start().await;
        let flatpak = &client.flatpak;
        let (hello, other) = (world.app_ref(HELLO), world.app_ref(OTHER));
        let remotes = flatpak.remotes().await.unwrap();
        assert_eq!(strings(&remotes, "name"), ["test"]);
        assert_eq!(string(&remotes[0], "url"), world.address("repo"));
        assert_eq!(remotes[0]["enabled"], true.into());

        assert!(flatpak.search("hello", 10).await.unwrap().is_empty());
        let finished = client.succeeds(flatpak.refresh().await).await;
        assert_eq!(
            finished.stages,
            ["fetching catalogues", "looking for updates"]
        );
        let found = flatpak.search("hello", 10).await.unwrap();
        assert_eq!(found.len(), 1);
        assert_eq!(string(&found[0], "id"), HELLO);
        assert_eq!(string(&found[0], "ref"), hello);
        assert_eq!(string(&found[0], "remote"), "test");
        assert_eq!(string(&found[0], "name"), "Hello");
        assert_eq!(string(&found[0], "summary"), "Says Hello");
        assert_eq!(found[0]["installed"], false.into());
        assert_eq!(
            fs::read_to_string(string(&found[0], "icon")).unwrap(),
            "icon"
        );
        assert_eq!(flatpak.search("greeting", 1).await.unwrap().len(), 1);
        assert_eq!(flatpak.search("", 10).await.unwrap().len(), 2);

        // The runtime comes along.
        let finished = client.succeeds(flatpak.install("test", &hello).await).await;
        assert_eq!(finished.stages, ["preparing", "installing"]);
        assert_eq!(
            client.installed().await,
            [hello.clone(), world.runtime_ref()]
        );
        let installed = flatpak.installed().await.unwrap();
        assert_eq!(string(&installed[0], "id"), HELLO);
        assert_eq!(string(&installed[0], "name"), "Hello");
        assert_eq!(string(&installed[0], "version"), "1.0");
        assert_eq!(string(&installed[0], "summary"), "Says Hello");
        assert_eq!(string(&installed[0], "remote"), "test");
        assert_eq!(string(&installed[0], "kind"), "app");
        assert_eq!(string(&installed[1], "kind"), "runtime");
        assert!(string(&installed[0], "icon").ends_with("/org.test.Hello.svg"));
        assert!(fs::metadata(string(&installed[0], "icon")).is_ok());
        let bytes: u64 = installed[0]["installedBytes"]
            .try_clone()
            .unwrap()
            .try_into()
            .unwrap();
        assert!(bytes > 0);
        let found = flatpak.search("hello", 10).await.unwrap();
        assert_eq!(found[0]["installed"], true.into());
        client.succeeds(flatpak.install("test", &other).await).await;

        // New versions of both.
        world.publish("repo", &App::new(HELLO, "2.0"));
        world.publish("repo", &App::new(OTHER, "2.0"));
        assert!(client.updates().await.is_empty());
        client.succeeds(flatpak.refresh().await).await;
        let updates = flatpak.updates().await.unwrap();
        assert_eq!(strings(&updates, "ref"), [hello.clone(), other.clone()]);
        assert_eq!(strings(&updates, "id"), [HELLO, OTHER]);
        assert_eq!(strings(&updates, "name"), ["Hello", "Other"]);
        let bytes: u64 = updates[0]["downloadBytes"]
            .try_clone()
            .unwrap()
            .try_into()
            .unwrap();
        assert!(bytes > 0);

        let finished = client.succeeds(flatpak.update(&[&hello]).await).await;
        assert_eq!(finished.stages, ["preparing", "updating"]);
        assert_eq!(client.updates().await, [other.as_str()]);
        let installed = flatpak.installed().await.unwrap();
        assert_eq!(strings(&installed, "version")[..2], ["2.0", "1.0"]);
        client.succeeds(flatpak.update(&[]).await).await;
        assert!(client.updates().await.is_empty());
        let installed = flatpak.installed().await.unwrap();
        assert_eq!(strings(&installed, "version")[..2], ["2.0", "2.0"]);
        // Nothing left to do.
        client.succeeds(flatpak.update(&[]).await).await;

        world.write("home/.var/app/org.test.Hello/data/file", "mine");
        world.write("home/.var/app/org.test.Other/data/file", "mine");
        let finished = client.succeeds(flatpak.uninstall(&hello, true).await).await;
        assert_eq!(finished.stages, ["preparing", "removing", "deleting data"]);
        assert!(!world.path("home/.var/app/org.test.Hello").exists());
        client
            .succeeds(flatpak.uninstall(&other, false).await)
            .await;
        assert!(
            world
                .path("home/.var/app/org.test.Other/data/file")
                .exists()
        );
        assert_eq!(client.installed().await, [world.runtime_ref()]);
    });
}

#[test]
fn gives_details_in_the_language_of_the_person() {
    isolated(
        "gives_details_in_the_language_of_the_person",
        async |world| {
            world.standard();
            let options = Options {
                languages: vec!["de_DE.UTF-8".into(), "de_DE".into(), "de".into()],
                ..world.options()
            };
            let client = world.start_with(options).await;
            client.is_available(true).await;
            let flatpak = &client.flatpak;
            assert_eq!(error_name(flatpak.details(HELLO).await), "NotFound");
            client.succeeds(flatpak.refresh().await).await;
            let details = flatpak.details(HELLO).await.unwrap();
            for (key, value) in [
                ("id", HELLO),
                ("remote", "test"),
                ("name", "Hello auf Deutsch"),
                ("summary", "Says Hello"),
                ("description", "Shows Hello.\n\n• fast"),
                ("developer", "Test Team"),
                ("license", "MIT"),
                ("homepage", "https://example.org/"),
                ("version", "1.0"),
            ] {
                assert_eq!(string(&details, key), value, "{key}");
            }
            assert_eq!(string(&details, "ref"), world.app_ref(HELLO));
            assert_eq!(details["installed"], false.into());
            let screenshots: Vec<String> = details["screenshots"]
                .try_clone()
                .unwrap()
                .try_into()
                .unwrap();
            assert_eq!(screenshots, ["https://example.org/1.png"]);
            assert_eq!(error_name(flatpak.details("org.test.No").await), "NotFound");

            // An installed application has its own data when the catalogue is gone.
            client
                .succeeds(flatpak.install("test", &world.app_ref(HELLO)).await)
                .await;
            fs::remove_dir_all(world.path("installation/appstream")).unwrap();
            assert!(flatpak.search("", 10).await.unwrap().is_empty());
            let details = flatpak.details(HELLO).await.unwrap();
            assert_eq!(string(&details, "name"), "Hello auf Deutsch");
            assert_eq!(string(&details, "description"), "Shows Hello.\n\n• fast");
            assert_eq!(string(&details, "ref"), world.app_ref(HELLO));
            assert_eq!(details["installed"], true.into());
        },
    );
}

#[test]
fn updates_do_not_add_languages() {
    isolated("updates_do_not_add_languages", async |world| {
        world.publish_runtime("repo", &[]);
        let app = |version| App {
            translated: true,
            ..App::new(HELLO, version)
        };
        world.publish("repo", &app("1.0"));
        world.add_remote("test", &world.address("repo"));
        world.flatpak(&["config", "--set", "languages", "de"]);
        let client = world.start().await;
        let flatpak = &client.flatpak;
        let hello = world.app_ref(HELLO);
        client.succeeds(flatpak.install("test", &hello).await).await;
        let files = world.path(&format!(
            "installation/runtime/{HELLO}.Locale/{}/stable/active/files",
            world.arch()
        ));
        assert!(files.join("de/version").exists());
        assert!(!files.join("fr").exists());
        // The missing languages are no update.
        client.succeeds(flatpak.refresh().await).await;
        assert!(client.updates().await.is_empty());

        world.publish("repo", &app("2.0"));
        client.succeeds(flatpak.refresh().await).await;
        assert_eq!(client.updates().await.len(), 2);
        client.succeeds(flatpak.update(&[]).await).await;
        assert_eq!(fs::read_to_string(files.join("de/version")).unwrap(), "2.0");
        assert!(!files.join("fr").exists());
    });
}

#[test]
fn refuses_what_is_wrong() {
    isolated("refuses_what_is_wrong", async |world| {
        world.standard();
        world.add_remote("off", &world.address("repo"));
        world.flatpak(&["remote-modify", "--disable", "off"]);
        let client = world.start().await;
        let flatpak = &client.flatpak;
        let hello = world.app_ref(HELLO);
        let invalid = "InvalidArgument";
        for remote in ["", "-u", "file:///srv", "../test"] {
            assert_eq!(error_name(flatpak.install(remote, &hello).await), invalid);
        }
        for text in ["", HELLO, "app/../x86_64/stable", "app/a/b/c/d"] {
            assert_eq!(error_name(flatpak.install("test", text).await), invalid);
            assert_eq!(error_name(flatpak.uninstall(text, true).await), invalid);
            assert_eq!(error_name(flatpak.update(&[text]).await), invalid);
        }
        assert_eq!(error_name(flatpak.details("../..").await), invalid);
        let long = "a".repeat(300);
        assert_eq!(error_name(flatpak.search(&long, 1).await), invalid);
        let runtime = world.runtime_ref();
        assert_eq!(error_name(flatpak.uninstall(&runtime, true).await), invalid);
        assert_eq!(error_name(flatpak.install("off", &hello).await), invalid);

        assert_eq!(
            error_name(flatpak.install("nowhere", &hello).await),
            "NotFound"
        );
        assert_eq!(
            error_name(flatpak.uninstall(&hello, false).await),
            "NotFound"
        );
        assert_eq!(error_name(flatpak.update(&[&hello]).await), "NotFound");
        assert_eq!(error_name(flatpak.cancel_job("99").await), "NotFound");
        assert!(flatpak.jobs().await.unwrap().is_empty());

        let missing = world.app_ref("org.test.Missing");
        client
            .fails(flatpak.install("test", &missing).await, "NotFound")
            .await;
        world.publish(
            "repo",
            &App {
                runtime: "org.test.NoPlatform",
                ..App::new("org.test.Homeless", "1.0")
            },
        );
        let homeless = world.app_ref("org.test.Homeless");
        let finished = client
            .fails(flatpak.install("test", &homeless).await, "NotFound")
            .await;
        assert!(
            finished.message.contains("org.test.NoPlatform"),
            "{finished:?}"
        );
        assert!(client.installed().await.is_empty());

        client.succeeds(flatpak.install("test", &hello).await).await;
        assert_eq!(error_name(flatpak.install("test", &hello).await), invalid);
    });
}

#[test]
fn keeps_data_that_is_still_used() {
    isolated("keeps_data_that_is_still_used", async |world| {
        world.standard();
        let client = world.start().await;
        let flatpak = &client.flatpak;
        let hello = world.app_ref(HELLO);
        client.succeeds(flatpak.install("test", &hello).await).await;
        let data = "home/.var/app/org.test.Hello/file";
        world.write(data, "mine");

        // The person has the application a second time.
        let personal = world.path("personal/app/org.test.Hello");
        fs::create_dir_all(&personal).unwrap();
        let finished = client
            .fails(flatpak.uninstall(&hello, true).await, "Busy")
            .await;
        assert!(finished.message.contains("personal"), "{finished:?}");
        fs::remove_dir_all(&personal).unwrap();

        // It runs. Flatpak marks that with a locked file.
        let instance = "runtime/.flatpak/1234";
        world.write(&format!("{instance}/.ref"), "");
        world.write(
            &format!("{instance}/info"),
            &format!("[Application]\nname={HELLO}\n"),
        );
        let mut running = world
            .command("python3")
            .args(["-c", LOCK])
            .arg(world.path(instance))
            .stdout(Stdio::piped())
            .spawn()
            .unwrap();
        let mut line = String::new();
        BufReader::new(running.stdout.take().unwrap())
            .read_line(&mut line)
            .unwrap();
        let running = Process(running);
        assert_eq!(line.trim(), "ready");
        let finished = client
            .fails(flatpak.uninstall(&hello, true).await, "Busy")
            .await;
        assert!(finished.message.contains("running"), "{finished:?}");
        assert_eq!(client.installed().await.len(), 2);
        assert!(world.path(data).exists());
        drop(running);
        fs::remove_dir_all(world.path(instance)).unwrap();

        // A link must not lead the removal somewhere else.
        fs::rename(world.path("home/.var"), world.path("home/elsewhere")).unwrap();
        std::os::unix::fs::symlink(world.path("home/elsewhere"), world.path("home/.var")).unwrap();
        client
            .fails(flatpak.uninstall(&hello, true).await, "Failed")
            .await;
        assert!(
            world
                .path("home/elsewhere/app/org.test.Hello/file")
                .exists()
        );
        // Known before anything is removed.
        assert_eq!(client.installed().await.len(), 2);
    });
}

#[test]
fn keeps_data_that_another_system_installation_uses() {
    isolated(
        "keeps_data_that_another_system_installation_uses",
        async |world| {
            world.standard();
            let client = world.start().await;
            let flatpak = &client.flatpak;
            let hello = world.app_ref(HELLO);
            client.succeeds(flatpak.install("test", &hello).await).await;
            let data = "home/.var/app/org.test.Hello/file";
            world.write(data, "mine");

            let configure = |folder: &str| {
                world.write(
                    "config/installations.d/extra.conf",
                    &format!(
                        "[Installation \"extra\"]\nPath={}\n",
                        world.path(folder).display()
                    ),
                );
            };
            // It may be on a disk that is not there now.
            configure("missing");
            let finished = client
                .fails(flatpak.uninstall(&hello, true).await, "Failed")
                .await;
            assert!(finished.message.contains("extra"), "{finished:?}");
            // This one cannot be opened, which libflatpak hides.
            world.write("broken/repo", "not a folder");
            configure("broken");
            let finished = client
                .fails(flatpak.uninstall(&hello, true).await, "Failed")
                .await;
            assert!(finished.message.contains("extra"), "{finished:?}");

            let extra = |arguments: &[&str]| {
                let output = world
                    .command("flatpak")
                    .env("FLATPAK_USER_DIR", world.path("extra"))
                    .arg("--user")
                    .args(arguments)
                    .output()
                    .unwrap();
                assert!(output.status.success(), "{output:?}");
            };
            extra(&[
                "remote-add",
                "--no-gpg-verify",
                "test",
                &world.address("repo"),
            ]);
            extra(&["install", "-y", "test", HELLO]);
            configure("extra");
            let finished = client
                .fails(flatpak.uninstall(&hello, true).await, "Busy")
                .await;
            assert!(finished.message.contains("extra"), "{finished:?}");
            assert!(world.path(data).exists());
            assert_eq!(client.installed().await.len(), 2);

            extra(&["uninstall", "-y", HELLO]);
            client.succeeds(flatpak.uninstall(&hello, true).await).await;
            assert!(!world.path(data).exists());
        },
    );
}

const LOCK: &str = "
import fcntl, os, sys, time
folder = sys.argv[1]
open(folder + '/pid', 'w').write(str(os.getpid()))
file = open(folder + '/.ref', 'r+')
fcntl.lockf(file, fcntl.LOCK_EX)
print('ready', flush=True)
time.sleep(600)
";

#[test]
fn notices_other_programs() {
    isolated("notices_other_programs", async |world| {
        world.standard();
        let client = world.start().await;
        let flatpak = &client.flatpak;
        let hello = world.app_ref(HELLO);
        let properties = zbus::fdo::PropertiesProxy::builder(&client.connection)
            .destination(SERVICE)
            .path(format!("{ROOT_PATH}/Flatpak"))
            .build()
            .await
            .unwrap();
        let mut changes = properties.receive_properties_changed().await.unwrap();

        world.flatpak(&["install", "-y", "test", HELLO]);
        eventually("the application appears", async || {
            client.installed().await.contains(&hello)
        })
        .await;
        let change = changes.next().await.unwrap();
        let change = change.args().unwrap();
        let names: Vec<_> = change.changed_properties().keys().copied().collect();
        assert_eq!(names, ["Installed"], "announced without a change");

        world.publish("repo", &App::new(HELLO, "2.0"));
        client.succeeds(flatpak.refresh().await).await;
        assert_eq!(client.updates().await, [hello.as_str()]);
        world.flatpak(&["update", "-y"]);
        eventually("the update disappears", async || {
            client.updates().await.is_empty()
        })
        .await;

        world.flatpak(&["uninstall", "-y", HELLO]);
        eventually("the application disappears", async || {
            !client.installed().await.contains(&hello)
        })
        .await;

        world.add_remote("second", &world.address("repo"));
        eventually("the remote appears", async || {
            client.remotes().await == ["second", "test"]
        })
        .await;
        world.flatpak(&["remote-modify", "--disable", "second"]);
        eventually("the remote is disabled", async || {
            flatpak.remotes().await.unwrap()[0]["enabled"] == false.into()
        })
        .await;
        // Catalogue data is found without a signal.
        world.flatpak(&["update", "--appstream", "test"]);
        assert_eq!(flatpak.search("", 10).await.unwrap().len(), 2);
    });
}

#[test]
fn recovers_when_the_installation_does() {
    isolated("recovers_when_the_installation_does", async |world| {
        // A repository without its configuration.
        fs::create_dir_all(world.path("installation/repo")).unwrap();
        let client = world.start_with(world.options()).await;
        let flatpak = &client.flatpak;
        assert_eq!(error_name(flatpak.refresh().await), "NotAvailable");
        assert_eq!(error_name(flatpak.search("a", 1).await), "NotAvailable");
        assert_eq!(error_name(flatpak.details(HELLO).await), "NotAvailable");
        assert_eq!(error_name(flatpak.update(&[]).await), "NotAvailable");
        assert_eq!(error_name(flatpak.enable_flathub().await), "NotAvailable");
        client.is_available(false).await;
        assert!(client.installed().await.is_empty());

        fs::remove_dir_all(world.path("installation")).unwrap();
        world.standard();
        client.is_available(true).await;
        // The installation exists for a moment without the remote.
        eventually("the remote is there", async || {
            client.remotes().await == ["test"]
        })
        .await;
    });
}

#[test]
fn cancels_running_and_waiting_jobs() {
    isolated("cancels_running_and_waiting_jobs", async |world| {
        world.standard();
        // Takes connections and never answers.
        let silent = TcpListener::bind("127.0.0.1:0").unwrap();
        let address = format!("http://{}", silent.local_addr().unwrap());
        world.add_remote("silent", &world.address("repo"));
        world.move_remote("silent", &address);
        let client = world.start().await;
        let flatpak = &client.flatpak;
        let running = flatpak.refresh().await.unwrap();
        let waiting = flatpak
            .install("test", &world.app_ref(HELLO))
            .await
            .unwrap();
        eventually("the second job waits", async || {
            strings(&flatpak.jobs().await.unwrap(), "stage") == ["fetching catalogues", "waiting"]
        })
        .await;
        let jobs = flatpak.jobs().await.unwrap();
        assert_eq!(strings(&jobs, "kind"), ["refresh", "install"]);

        flatpak.cancel_job(&waiting).await.unwrap();
        client.fails(Ok(waiting), "Cancelled").await;
        assert_eq!(flatpak.jobs().await.unwrap().len(), 1);
        flatpak.cancel_job(&running).await.unwrap();
        client.fails(Ok(running), "Cancelled").await;
        assert!(flatpak.jobs().await.unwrap().is_empty());
        assert!(client.installed().await.is_empty());
        // The next job can run once the server is gone.
        drop(silent);
        client
            .succeeds(flatpak.install("test", &world.app_ref(HELLO)).await)
            .await;
    });
}

#[test]
fn a_broken_remote_does_not_stop_the_others() {
    isolated("a_broken_remote_does_not_stop_the_others", async |world| {
        world.standard();
        world.publish_runtime("gone", &[]);
        world.publish("gone", &App::new("org.test.Gone", "1.0"));
        world.add_remote("gone", &world.address("gone"));
        // A port that nobody listens on.
        let closed = {
            let listener = TcpListener::bind("127.0.0.1:0").unwrap();
            format!("http://{}", listener.local_addr().unwrap())
        };
        let client = world.start().await;
        let flatpak = &client.flatpak;
        let (hello, gone) = (world.app_ref(HELLO), world.app_ref("org.test.Gone"));
        client.succeeds(flatpak.install("test", &hello).await).await;
        client.succeeds(flatpak.install("gone", &gone).await).await;

        world.publish("repo", &App::new(HELLO, "2.0"));
        world.move_remote("gone", &closed);
        let finished = client.fails(flatpak.refresh().await, "Failed").await;
        assert!(finished.message.contains("gone"), "{finished:?}");
        assert_eq!(client.updates().await, [hello.as_str()]);
        assert_eq!(flatpak.search("hello", 10).await.unwrap().len(), 1);

        // The failure is told, and the possible update is done.
        let finished = client.fails(flatpak.update(&[]).await, "Failed").await;
        assert!(finished.message.contains("gone"), "{finished:?}");
        let installed = flatpak.installed().await.unwrap();
        let updated = installed
            .iter()
            .find(|installed| string(installed, "ref") == hello)
            .unwrap();
        assert_eq!(string(updated, "version"), "2.0");
        assert!(client.updates().await.is_empty());
    });
}

#[test]
fn enables_flathub() {
    isolated("enables_flathub", async |world| {
        let client = world.start().await;
        let flatpak = &client.flatpak;
        flatpak.enable_flathub().await.unwrap();
        let remotes = flatpak.remotes().await.unwrap();
        assert_eq!(remotes.len(), 1);
        assert_eq!(string(&remotes[0], "name"), "flathub");
        assert_eq!(string(&remotes[0], "title"), "Flathub");
        assert_eq!(string(&remotes[0], "url"), "https://dl.flathub.org/repo/");
        assert_eq!(remotes[0]["enabled"], true.into());
        // The signing key came along and signatures are required.
        assert!(
            world
                .path("installation/repo/flathub.trustedkeys.gpg")
                .exists()
        );
        let config = fs::read_to_string(world.path("installation/repo/config")).unwrap();
        assert!(config.contains("gpg-verify=true"), "{config}");

        flatpak.enable_flathub().await.unwrap();
        assert_eq!(client.remotes().await, ["flathub"]);

        world.flatpak(&["remote-modify", "--disable", "flathub"]);
        flatpak.enable_flathub().await.unwrap();
        let remotes = flatpak.remotes().await.unwrap();
        assert_eq!(remotes[0]["enabled"], true.into());

        world.flatpak(&["remote-delete", "flathub"]);
        world.add_remote("flathub", "https://example.invalid/repo/");
        assert_eq!(error_name(flatpak.enable_flathub().await), "Failed");
    });
}

/// An authenticator that wants to open a web page, as shops do.
struct Authenticator;

#[zbus::interface(name = "org.freedesktop.Flatpak.Authenticator")]
impl Authenticator {
    #[zbus(property, name = "version")]
    fn version(&self) -> u32 {
        1
    }

    #[allow(clippy::too_many_arguments)]
    async fn request_ref_tokens(
        &self,
        handle_token: String,
        _authenticator_options: nexus_core::Dict,
        _remote: String,
        _remote_uri: String,
        _refs: Vec<(String, String, i32, nexus_core::Dict)>,
        _options: nexus_core::Dict,
        _parent_window: String,
        #[zbus(header)] header: zbus::message::Header<'_>,
        #[zbus(connection)] connection: &zbus::Connection,
    ) -> zbus::fdo::Result<zbus::OwnedObjectPath> {
        let sender = header.sender().unwrap().trim_start_matches(':');
        let path = format!(
            "/org/freedesktop/Flatpak/Authenticator/request/{}/{handle_token}",
            sender.replace('.', "_")
        );
        let server = connection.object_server();
        server.at(path.as_str(), Request).await?;
        let request = server.interface::<_, Request>(path.as_str()).await?;
        tokio::spawn(async move {
            let options = nexus_core::Dict::new();
            Request::webflow(request.signal_emitter(), "https://example.org/buy", options)
                .await
                .unwrap();
        });
        Ok(path.try_into().unwrap())
    }
}

struct Request;

#[zbus::interface(name = "org.freedesktop.Flatpak.AuthenticatorRequest")]
impl Request {
    async fn close(
        &self,
        #[zbus(signal_emitter)] emitter: zbus::object_server::SignalEmitter<'_>,
    ) -> zbus::fdo::Result<()> {
        Self::response(&emitter, 1, nexus_core::Dict::new()).await?;
        Ok(())
    }

    #[zbus(signal)]
    async fn webflow(
        emitter: &zbus::object_server::SignalEmitter<'_>,
        uri: &str,
        options: nexus_core::Dict,
    ) -> zbus::Result<()>;

    #[zbus(signal)]
    async fn response(
        emitter: &zbus::object_server::SignalEmitter<'_>,
        response: u32,
        results: nexus_core::Dict,
    ) -> zbus::Result<()>;
}

#[test]
fn refuses_a_sign_in() {
    isolated("refuses_a_sign_in", async |world| {
        let (_bus, connection) = world.bus("session").await;
        connection
            .object_server()
            .at("/org/freedesktop/Flatpak/Authenticator", Authenticator)
            .await
            .unwrap();
        connection.request_name("org.test.Shop").await.unwrap();
        world.publish_runtime("repo", &[]);
        world.publish(
            "repo",
            &App {
                export: vec!["--token-type=2".into()],
                ..App::new(HELLO, "1.0")
            },
        );
        world.flatpak(&[
            "remote-add",
            "--no-gpg-verify",
            "--authenticator-name=org.test.Shop",
            "shop",
            &world.address("repo"),
        ]);
        let client = world.start().await;
        let job = client.flatpak.install("shop", &world.app_ref(HELLO)).await;
        let finished = client.fails(job, "NotAuthorized").await;
        assert!(finished.message.contains("sign-in"), "{finished:?}");
        assert!(finished.message.contains("shop"), "{finished:?}");
        assert!(client.installed().await.is_empty());
    });
}

/// The way of the real system: the service has no rights, and Flatpak's system
/// helper asks polkit.
#[test]
fn uses_the_system_helper() {
    isolated("uses_the_system_helper", async |world| {
        let (_bus, system) = world.bus("system").await;
        let _polkit = Process(
            world
                .command("python3")
                .args(["-m", "dbusmock", "--system", "--template", "polkitd"])
                .stdout(Stdio::null())
                .spawn()
                .unwrap(),
        );
        nexus_core::testing::wait_for_name(&system, "org.freedesktop.PolicyKit1").await;
        let allow = async |allowed: bool| {
            system
                .call_method(
                    Some("org.freedesktop.PolicyKit1"),
                    "/org/freedesktop/PolicyKit1/Authority",
                    Some("org.freedesktop.DBus.Mock"),
                    "AllowUnknown",
                    &(allowed,),
                )
                .await
                .unwrap();
        };

        // The helper takes only signed applications.
        let keys = world.path("keys");
        fs::create_dir(&keys).unwrap();
        fs::set_permissions(&keys, std::os::unix::fs::PermissionsExt::from_mode(0o700)).unwrap();
        let home = keys.to_str().unwrap();
        world.run(
            "gpg",
            &[
                "--homedir",
                home,
                "--batch",
                "--passphrase",
                "",
                "--quick-generate-key",
                "test@example.org",
                "ed25519",
                "sign",
            ],
        );
        let public = world.path("key.gpg");
        world.run(
            "gpg",
            &[
                "--homedir",
                home,
                "--output",
                public.to_str().unwrap(),
                "--export",
                "test@example.org",
            ],
        );
        let sign = vec![
            "--gpg-sign=test@example.org".to_owned(),
            format!("--gpg-homedir={home}"),
        ];
        let app = |version| App {
            export: sign.clone(),
            ..App::new(HELLO, version)
        };
        world.publish_runtime("repo", &sign);
        world.publish("repo", &app("1.0"));

        let _helper = Process(
            world
                .command("/usr/libexec/flatpak-system-helper")
                .arg("--no-idle-exit")
                .env("FLATPAK_DISABLE_REVOKEFS", "1")
                .spawn()
                .unwrap(),
        );
        nexus_core::testing::wait_for_name(&system, "org.freedesktop.Flatpak.SystemHelper").await;

        assert_eq!(
            world.options().personal_installation,
            world.path("personal")
        );
        let options = Options::from_environment();
        assert_eq!(options.location, Location::System);
        assert_eq!(options.home, world.path("home"));
        allow(true).await;
        let client = world.start_with(options).await;
        client.is_available(true).await;
        let flatpak = &client.flatpak;
        world.run(
            "flatpak",
            &[
                "--system",
                "remote-add",
                "--gpg-import",
                public.to_str().unwrap(),
                "test",
                &world.address("repo"),
            ],
        );
        eventually("the remote appears", async || {
            client.remotes().await == ["test"]
        })
        .await;
        let hello = world.app_ref(HELLO);

        allow(false).await;
        client
            .fails(flatpak.install("test", &hello).await, "NotAuthorized")
            .await;
        assert_eq!(error_name(flatpak.enable_flathub().await), "NotAuthorized");
        assert_eq!(client.remotes().await, ["test"]);
        assert!(client.installed().await.is_empty());

        allow(true).await;
        client.succeeds(flatpak.refresh().await).await;
        assert_eq!(flatpak.search("hello", 5).await.unwrap().len(), 1);
        client.succeeds(flatpak.install("test", &hello).await).await;
        assert_eq!(
            client.installed().await,
            [hello.clone(), world.runtime_ref()]
        );
        world.publish("repo", &app("2.0"));
        client.succeeds(flatpak.refresh().await).await;
        assert_eq!(client.updates().await, [hello.as_str()]);
        client.succeeds(flatpak.update(&[]).await).await;
        let installed = flatpak.installed().await.unwrap();
        assert_eq!(string(&installed[0], "version"), "2.0");
        flatpak.enable_flathub().await.unwrap();
        assert_eq!(client.remotes().await, ["flathub", "test"]);

        allow(false).await;
        client
            .fails(flatpak.uninstall(&hello, false).await, "NotAuthorized")
            .await;
        allow(true).await;
        client
            .succeeds(flatpak.uninstall(&hello, false).await)
            .await;
        assert_eq!(client.installed().await, [world.runtime_ref()]);
    });
}
