//! A Flatpak world in a temporary folder: a repository with small applications,
//! an installation and a home folder. The real ones are never used.

use std::fs;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

use flate2::Compression;
use flate2::write::GzEncoder;
use futures_util::StreamExt;
use nexus_core::bus::SERVICE;
use nexus_core::testing::{Process, TestBuses, eventually};
use nexus_core::{Context, Dict};
use nexus_flatpak::{Location, Options};
use zbus::proxy::{CacheProperties, SignalStream};

pub const HELLO: &str = "org.test.Hello";
pub const OTHER: &str = "org.test.Other";

#[zbus::proxy(
    interface = "io.github.davidgelmann.Nexus1.Flatpak",
    default_path = "/io/github/davidgelmann/Nexus1/Flatpak"
)]
pub trait Flatpak {
    #[zbus(property)]
    fn available(&self) -> zbus::Result<bool>;
    #[zbus(property)]
    fn remotes(&self) -> zbus::Result<Vec<Dict>>;
    #[zbus(property)]
    fn installed(&self) -> zbus::Result<Vec<Dict>>;
    #[zbus(property)]
    fn updates(&self) -> zbus::Result<Vec<Dict>>;
    #[zbus(property)]
    fn jobs(&self) -> zbus::Result<Vec<Dict>>;
    fn refresh(&self) -> zbus::Result<String>;
    fn enable_flathub(&self) -> zbus::Result<()>;
    fn search(&self, text: &str, limit: u32) -> zbus::Result<Vec<Dict>>;
    fn details(&self, id: &str) -> zbus::Result<Dict>;
    fn install(&self, remote: &str, r#ref: &str) -> zbus::Result<String>;
    fn uninstall(&self, r#ref: &str, delete_data: bool) -> zbus::Result<String>;
    fn update(&self, refs: &[&str]) -> zbus::Result<String>;
    fn cancel_job(&self, job: &str) -> zbus::Result<()>;
}

/// Runs `test` in a process of its own, in which every variable that Flatpak
/// reads leads into a temporary folder. Variables can only be set safely for a
/// new process.
pub fn isolated(name: &str, test: impl AsyncFn(World)) {
    if let Some(root) = std::env::var_os("NEXUS_TEST_WORLD") {
        nexus_core::logging::init();
        tokio::runtime::Builder::new_multi_thread()
            .worker_threads(2)
            .enable_all()
            .build()
            .unwrap()
            .block_on(test(World {
                root: PathBuf::from(root),
            }));
        return;
    }
    let folder = tempfile::tempdir().unwrap();
    let world = World {
        root: folder.path().to_owned(),
    };
    for path in ["home", "config", "data", "triggers", "run", "runtime"] {
        fs::create_dir(world.path(path)).unwrap();
        let private = std::os::unix::fs::PermissionsExt::from_mode(0o700);
        fs::set_permissions(world.path(path), private).unwrap();
    }
    let mut command = Command::new(std::env::current_exe().unwrap());
    command.args(["--exact", name, "--nocapture"]);
    // The system helper is only used by, and only works for, ordinary people.
    if name == "uses_the_system_helper" && is_root() {
        use std::os::unix::process::CommandExt;
        for path in ["", "home", "config", "data", "triggers", "run", "runtime"] {
            std::os::unix::fs::chown(world.path(path), Some(NOBODY), Some(NOBODY)).unwrap();
        }
        command.uid(NOBODY).gid(NOBODY);
    }
    let output = world
        .environment(&mut command)
        .env("NEXUS_TEST_WORLD", &world.root)
        .stdin(Stdio::null())
        .output()
        .unwrap();
    assert!(
        output.status.success(),
        "{}\n{}",
        String::from_utf8_lossy(&output.stdout),
        String::from_utf8_lossy(&output.stderr)
    );
}

const NOBODY: u32 = 65534;

fn is_root() -> bool {
    use std::os::unix::fs::MetadataExt;
    fs::metadata("/proc/self").unwrap().uid() == 0
}

pub struct World {
    pub root: PathBuf,
}

/// What an application in the repository looks like.
pub struct App {
    pub id: &'static str,
    pub version: &'static str,
    pub runtime: &'static str,
    /// Has translations in an extension of its own.
    pub translated: bool,
    /// More arguments for `flatpak build-export`.
    pub export: Vec<String>,
}

impl App {
    pub fn new(id: &'static str, version: &'static str) -> Self {
        Self {
            id,
            version,
            runtime: "org.test.Platform",
            translated: false,
            export: Vec::new(),
        }
    }
}

impl World {
    pub fn path(&self, path: &str) -> PathBuf {
        self.root.join(path)
    }

    pub fn write(&self, path: &str, content: &str) {
        let path = self.path(path);
        fs::create_dir_all(path.parent().unwrap()).unwrap();
        fs::write(path, content).unwrap();
    }

    fn environment<'a>(&self, command: &'a mut Command) -> &'a mut Command {
        for name in [
            "LANGUAGE",
            "LC_ALL",
            "LC_MESSAGES",
            "http_proxy",
            "https_proxy",
            "HTTP_PROXY",
            "HTTPS_PROXY",
        ] {
            command.env_remove(name);
        }
        for (name, path) in [
            ("HOME", "home"),
            ("XDG_DATA_HOME", "home/data"),
            ("XDG_CONFIG_HOME", "home/config"),
            ("XDG_CACHE_HOME", "home/cache"),
            ("XDG_STATE_HOME", "home/state"),
            ("XDG_RUNTIME_DIR", "runtime"),
            ("FLATPAK_SYSTEM_DIR", "system"),
            ("FLATPAK_USER_DIR", "personal"),
            ("FLATPAK_SYSTEM_CACHE_DIR", "cache"),
            ("FLATPAK_CONFIG_DIR", "config"),
            ("FLATPAK_DATA_DIR", "data"),
            ("FLATPAK_RUN_DIR", "run"),
            // Empty: the real ones need a sandbox that containers forbid.
            ("FLATPAK_TRIGGERSDIR", "triggers"),
        ] {
            command.env(name, self.path(path));
        }
        for name in ["SESSION", "SYSTEM"] {
            command.env(
                format!("DBUS_{name}_BUS_ADDRESS"),
                format!("unix:path={}", self.path(&name.to_lowercase()).display()) + ".socket",
            );
        }
        command.env("LANG", "C.UTF-8").current_dir(&self.root)
    }

    /// A program with the environment of this world.
    pub fn command(&self, program: &str) -> Command {
        let mut command = Command::new(program);
        self.environment(&mut command);
        command
    }

    /// Runs a program and gives its output.
    pub fn run(&self, program: &str, arguments: &[&str]) -> String {
        run(self.command(program).args(arguments))
    }

    /// Runs `flatpak` for the installation of [`Self::options`], as another
    /// program would.
    pub fn flatpak(&self, arguments: &[&str]) -> String {
        run(self
            .command("flatpak")
            .env("FLATPAK_USER_DIR", self.path("installation"))
            .arg("--user")
            .args(arguments))
    }

    pub fn arch(&self) -> String {
        self.run("flatpak", &["--default-arch"]).trim().to_owned()
    }

    pub fn app_ref(&self, id: &str) -> String {
        format!("app/{id}/{}/stable", self.arch())
    }

    pub fn runtime_ref(&self) -> String {
        format!("runtime/org.test.Platform/{}/1", self.arch())
    }

    fn export(&self, folder: &Path, repository: &str, branch: &str, more: &[String]) {
        run(self
            .command("flatpak")
            .args(["build-export", "--disable-sandbox", "--files=files"])
            .args(more)
            .arg(self.path(repository))
            .arg(folder)
            .arg(branch));
    }

    /// Puts a runtime into a repository.
    pub fn publish_runtime(&self, repository: &str, more: &[String]) {
        let arch = self.arch();
        let base = format!("org.test.Platform/{arch}/1");
        self.write(
            "build/platform/metadata",
            &format!("[Runtime]\nname=org.test.Platform\nruntime={base}\nsdk={base}\n"),
        );
        self.write("build/platform/files/file", "content");
        let mut arguments = vec!["--runtime".to_owned()];
        arguments.extend_from_slice(more);
        let folder = self.path("build/platform");
        self.export(&folder, repository, "1", &arguments);
        self.update_repository(repository, more);
    }

    /// Puts an application with catalogue data into a repository.
    pub fn publish(&self, repository: &str, app: &App) {
        let App {
            id,
            version,
            runtime,
            ..
        } = app;
        let arch = self.arch();
        let base = format!("{runtime}/{arch}/1");
        let folder = format!("build/{id}");
        let mut metadata = format!("[Application]\nname={id}\nruntime={base}\nsdk={base}\n");
        if app.translated {
            metadata += &format!(
                "\n[Extension {id}.Locale]\ndirectory=share/runtime/locale\n\
                 autodelete=true\nlocale-subset=true\n"
            );
            self.publish_translations(repository, app);
        }
        self.write(&format!("{folder}/metadata"), &metadata);
        self.write(&format!("{folder}/files/version"), version);
        let icons = "share/icons/hicolor/scalable/apps";
        self.write(
            &format!("{folder}/export/{icons}/{id}.svg"),
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"64\" height=\"64\"/>",
        );
        let info = format!("{folder}/files/share/app-info");
        self.write(&format!("{info}/icons/flatpak/64x64/{id}.png"), "icon");
        let short = id.rsplit('.').next().unwrap();
        self.write(&format!("{info}/xmls/{id}.xml.gz"), "");
        let xml = format!(
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\
             <components version=\"0.8\"><component type=\"desktop\"><id>{id}.desktop</id>\
             <name>{short}</name><name xml:lang=\"de\">{short} auf Deutsch</name>\
             <summary>Says {short}</summary>\
             <description><p>Shows <em>{short}</em>.</p><ul><li>fast</li></ul></description>\
             <developer_name>Test Team</developer_name>\
             <project_license>MIT</project_license>\
             <url type=\"homepage\">https://example.org/</url>\
             <keywords><keyword>greeting</keyword></keywords>\
             <screenshots><screenshot type=\"default\">\
             <image type=\"source\">https://example.org/1.png</image></screenshot></screenshots>\
             <icon type=\"cached\" width=\"64\" height=\"64\">{id}.png</icon>\
             <releases><release version=\"{version}\" timestamp=\"1700000000\"/></releases>\
             </component></components>"
        );
        let file = fs::File::create(self.path(&format!("{info}/xmls/{id}.xml.gz"))).unwrap();
        let mut file = GzEncoder::new(file, Compression::fast());
        std::io::Write::write_all(&mut file, xml.as_bytes()).unwrap();
        file.finish().unwrap();
        self.export(&self.path(&folder), repository, "stable", &app.export);
        let signing: Vec<String> = app
            .export
            .iter()
            .filter(|argument| argument.starts_with("--gpg"))
            .cloned()
            .collect();
        self.update_repository(repository, &signing);
    }

    fn publish_translations(&self, repository: &str, app: &App) {
        let id = app.id;
        let arch = self.arch();
        let folder = format!("build/{id}.Locale");
        self.write(
            &format!("{folder}/metadata"),
            &format!("[Runtime]\nname={id}.Locale\n\n[ExtensionOf]\nref=app/{id}/{arch}/stable\n"),
        );
        for language in ["de", "en", "fr"] {
            self.write(&format!("{folder}/files/{language}/version"), app.version);
        }
        self.export(
            &self.path(&folder),
            repository,
            "stable",
            &["--runtime".to_owned()],
        );
    }

    fn update_repository(&self, repository: &str, signing: &[String]) {
        run(self
            .command("flatpak")
            .arg("build-update-repo")
            .args(signing)
            .arg(self.path(repository)));
    }

    pub fn address(&self, repository: &str) -> String {
        format!("file://{}", self.path(repository).display())
    }

    /// A repository "repo" with a runtime and two applications, which the
    /// installation has as the remote "test".
    pub fn standard(&self) {
        self.publish_runtime("repo", &[]);
        self.publish("repo", &App::new(HELLO, "1.0"));
        self.publish("repo", &App::new(OTHER, "1.0"));
        self.add_remote("test", &self.address("repo"));
    }

    pub fn add_remote(&self, name: &str, address: &str) {
        self.flatpak(&["remote-add", "--no-gpg-verify", name, address]);
    }

    /// Writes the address of a server into the configuration. `flatpak` would try
    /// to reach it.
    pub fn move_remote(&self, name: &str, address: &str) {
        let path = self.path("installation/repo/config");
        let mut config = String::new();
        let mut section = "";
        let old = fs::read_to_string(&path).unwrap();
        for line in old.lines() {
            if line.starts_with('[') {
                section = line;
            }
            if section == format!("[remote \"{name}\"]") && line.starts_with("url=") {
                config += &format!("url={address}\n");
            } else {
                config += &format!("{line}\n");
            }
        }
        assert_ne!(config, old);
        fs::write(path, config).unwrap();
    }

    /// Works on a folder that needs no system helper.
    pub fn options(&self) -> Options {
        Options {
            location: Location::Folder(self.path("installation")),
            ..Options::from_environment()
        }
    }

    pub async fn start(&self) -> Client {
        let client = self.start_with(self.options()).await;
        client.is_available(true).await;
        client
    }

    pub async fn start_with(&self, options: Options) -> Client {
        // For people other than root, libflatpak asks for parental controls there.
        let system_bus = if self.path("system.socket").exists() {
            None
        } else {
            Some(self.bus("system").await.0)
        };
        let buses = TestBuses::start();
        let context = buses.context().await;
        nexus_flatpak::start_with(&context, options).await.unwrap();
        Client::new(buses, system_bus, context).await
    }

    /// Starts a bus at the address that the environment names.
    pub async fn bus(&self, name: &str) -> (Process, zbus::Connection) {
        let address = format!("unix:path={}.socket", self.path(name).display());
        let bus = Process(
            Command::new("dbus-daemon")
                .args(["--session", "--nofork", "--address", &address])
                .spawn()
                .unwrap(),
        );
        eventually("the bus starts", async || connect(&address).await.is_ok()).await;
        let connection = connect(&address).await.unwrap();
        (bus, connection)
    }
}

async fn connect(address: &str) -> zbus::Result<zbus::Connection> {
    zbus::connection::Builder::address(address).build().await
}

fn run(command: &mut Command) -> String {
    let output = command.stdin(Stdio::null()).output().unwrap();
    assert!(
        output.status.success(),
        "{command:?}\n{}{}",
        String::from_utf8_lossy(&output.stdout),
        String::from_utf8_lossy(&output.stderr)
    );
    String::from_utf8(output.stdout).unwrap()
}

#[derive(Debug, PartialEq)]
pub struct Finished {
    pub success: bool,
    /// Without the common prefix.
    pub error: String,
    pub message: String,
    /// The stages that were reported, without repetitions.
    pub stages: Vec<String>,
}

/// A client of the service.
pub struct Client {
    pub flatpak: FlatpakProxy<'static>,
    pub connection: zbus::Connection,
    signals: tokio::sync::Mutex<SignalStream<'static>>,
    _context: Context,
    _buses: TestBuses,
    _system_bus: Option<Process>,
}

impl Client {
    async fn new(buses: TestBuses, system_bus: Option<Process>, context: Context) -> Self {
        let connection = buses.client().await;
        let flatpak = FlatpakProxy::builder(&connection)
            .destination(SERVICE)
            // Always ask, so that a missing signal is not hidden.
            .cache_properties(CacheProperties::No)
            .build()
            .await
            .unwrap();
        let signals = flatpak.inner().receive_all_signals().await.unwrap();
        Self {
            flatpak,
            connection,
            signals: tokio::sync::Mutex::new(signals),
            _context: context,
            _buses: buses,
            _system_bus: system_bus,
        }
    }

    pub async fn is_available(&self, expected: bool) {
        eventually("Available has the expected value", async || {
            self.flatpak.available().await.unwrap() == expected
        })
        .await;
    }

    /// Waits for the end of a job and checks that it is reported once.
    pub async fn finished(&self, job: &str) -> Finished {
        let mut signals = self.signals.lock().await;
        let mut stages: Vec<String> = Vec::new();
        let limit = std::time::Duration::from_secs(60);
        loop {
            let signal = tokio::time::timeout(limit, signals.next())
                .await
                .expect("the job does not end")
                .unwrap();
            match signal.header().member().unwrap().as_str() {
                "JobProgress" => {
                    let (id, fraction, stage): (String, f64, String) =
                        signal.body().deserialize().unwrap();
                    assert!(fraction == -1.0 || (0.0..=1.0).contains(&fraction));
                    if id == job && stages.last() != Some(&stage) {
                        stages.push(stage);
                    }
                }
                "JobFinished" => {
                    let (id, success, error, message): (String, bool, String, String) =
                        signal.body().deserialize().unwrap();
                    if id != job {
                        continue;
                    }
                    return Finished {
                        success,
                        error: error
                            .trim_start_matches("io.github.davidgelmann.Nexus1.Error.")
                            .to_owned(),
                        message,
                        stages,
                    };
                }
                _ => {}
            }
        }
    }

    pub async fn succeeds(&self, job: zbus::Result<String>) -> Finished {
        let finished = self.finished(&job.unwrap()).await;
        assert!(finished.success, "{finished:?}");
        assert_eq!(
            (finished.error.as_str(), finished.message.as_str()),
            ("", "")
        );
        finished
    }

    pub async fn fails(&self, job: zbus::Result<String>, error: &str) -> Finished {
        let finished = self.finished(&job.unwrap()).await;
        assert!(!finished.success);
        assert_eq!(finished.error, error, "{finished:?}");
        assert!(!finished.message.is_empty());
        finished
    }

    pub async fn installed(&self) -> Vec<String> {
        strings(&self.flatpak.installed().await.unwrap(), "ref")
    }

    pub async fn updates(&self) -> Vec<String> {
        strings(&self.flatpak.updates().await.unwrap(), "ref")
    }

    pub async fn remotes(&self) -> Vec<String> {
        strings(&self.flatpak.remotes().await.unwrap(), "name")
    }
}

pub fn strings(list: &[Dict], key: &str) -> Vec<String> {
    list.iter().map(|dict| string(dict, key)).collect()
}

pub fn string(dict: &Dict, key: &str) -> String {
    dict[key].try_clone().unwrap().try_into().unwrap()
}

/// The part of a method's error name after the common prefix.
pub fn error_name<T: std::fmt::Debug>(result: zbus::Result<T>) -> String {
    match result.unwrap_err() {
        zbus::Error::MethodError(name, _, _) => name
            .as_str()
            .trim_start_matches("io.github.davidgelmann.Nexus1.Error.")
            .to_owned(),
        other => panic!("{other}"),
    }
}
