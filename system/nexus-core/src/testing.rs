//! Test helpers. They panic on failure, which is what a test wants.
#![allow(clippy::unwrap_used, clippy::expect_used, clippy::panic)]

pub mod packagekit;

use std::collections::BTreeSet;
use std::io::{BufRead, BufReader};
use std::path::Path;
use std::process::{Child, Command, Stdio};
use std::time::Duration;

use zbus::{Connection, connection};
use zbus_xml::{ArgDirection, Interface, Node};

use crate::Context;
use crate::bus::SERVICE;

/// Two private buses that stand in for the session and the system bus. Tests
/// never touch the buses of the computer they run on.
#[derive(Debug)]
pub struct TestBuses {
    session: PrivateBus,
    system: PrivateBus,
}

impl TestBuses {
    pub fn start() -> Self {
        Self {
            session: PrivateBus::start(None),
            system: PrivateBus::start(None),
        }
    }

    /// Like [`TestBuses::start`], but the system bus starts the services
    /// described in `data/dbus-1/services` on demand.
    pub fn with_system_services(data: &Path) -> Self {
        Self {
            session: PrivateBus::start(None),
            system: PrivateBus::start(Some(data)),
        }
    }

    /// Ends the system bus, which closes all connections to it.
    pub fn stop_system_bus(&mut self) {
        self.system.process.stop();
    }

    /// The connections for `start` of a service. Owns the NEXUS bus name.
    pub async fn context(&self) -> Context {
        let session = self.session.connect().await;
        // Calls that arrive before the object server listens get no reply.
        let _ = session.object_server();
        session.request_name(SERVICE).await.unwrap();
        Context {
            session,
            system: self.system.connect().await,
        }
    }

    /// A client on the session bus, for calling NEXUS interfaces.
    pub async fn client(&self) -> Connection {
        self.session.connect().await
    }

    /// A connection to the system bus, for example to control a mock.
    pub async fn system_client(&self) -> Connection {
        self.system.connect().await
    }

    pub fn session_address(&self) -> &str {
        &self.session.address
    }

    pub fn system_address(&self) -> &str {
        &self.system.address
    }

    /// Starts a python-dbusmock template on the system bus and waits until it
    /// owns `name`. `parameters` is a JSON object. Dropping the result stops it.
    pub async fn mock(&self, template: &str, name: &str, parameters: &str) -> Process {
        let child = Command::new("python3")
            .args(["-m", "dbusmock", "--system", "--template", template])
            .args(["--parameters", parameters])
            .env("DBUS_SYSTEM_BUS_ADDRESS", &self.system.address)
            .env("DBUS_SESSION_BUS_ADDRESS", &self.session.address)
            .stdout(Stdio::null())
            .spawn()
            .expect("python3 is missing");
        let process = Process(child);
        wait_for_name(&self.system.connect().await, name).await;
        process
    }
}

/// A child process that ends with the test.
#[derive(Debug)]
pub struct Process(pub Child);

impl Process {
    fn stop(&mut self) {
        let _ = self.0.kill();
        let _ = self.0.wait();
    }
}

impl Drop for Process {
    fn drop(&mut self) {
        self.stop();
    }
}

#[derive(Debug)]
struct PrivateBus {
    address: String,
    process: Process,
}

impl PrivateBus {
    fn start(services: Option<&Path>) -> Self {
        let mut command = Command::new("dbus-daemon");
        command
            .args(["--session", "--nofork", "--print-address=1"])
            .stdout(Stdio::piped());
        if let Some(data) = services {
            command.env("XDG_DATA_HOME", data);
        }
        let mut child = command.spawn().expect("dbus-daemon is missing");
        let mut address = String::new();
        BufReader::new(child.stdout.take().unwrap())
            .read_line(&mut address)
            .unwrap();
        assert!(!address.trim().is_empty(), "dbus-daemon gave no address");
        Self {
            address: address.trim().to_owned(),
            process: Process(child),
        }
    }

    async fn connect(&self) -> Connection {
        connection::Builder::address(self.address.as_str())
            .build()
            .await
            .unwrap()
    }
}

/// Waits up to ten seconds until a program owns `name`.
pub async fn wait_for_name(connection: &Connection, name: &str) {
    let bus = zbus::fdo::DBusProxy::new(connection).await.unwrap();
    eventually(name, async || {
        bus.name_has_owner(name.try_into().unwrap()).await.unwrap()
    })
    .await;
}

/// Repeats `check` for up to ten seconds. Use it instead of a fixed sleep.
pub async fn eventually(what: &str, check: impl AsyncFn() -> bool) {
    for _ in 0..200 {
        if check().await {
            return;
        }
        tokio::time::sleep(Duration::from_millis(50)).await;
    }
    panic!("this did not happen within ten seconds: {what}");
}

/// Fails unless the object at `path` offers exactly the interface in `xml`, a
/// file from `system/interfaces`.
pub async fn assert_contract(client: &Connection, service: &str, path: &str, xml: &str) {
    let contract = Node::from_reader(xml.as_bytes()).unwrap();
    let expected = &contract.interfaces()[0];
    let reported = zbus::fdo::IntrospectableProxy::builder(client)
        .destination(service)
        .path(path)
        .build()
        .await
        .unwrap()
        .introspect()
        .await
        .unwrap();
    let reported = Node::from_reader(reported.as_bytes()).unwrap();
    let actual = reported
        .interfaces()
        .iter()
        .find(|interface| interface.name() == expected.name())
        .unwrap_or_else(|| panic!("{path} has no interface {}", expected.name()));
    let (expected, actual) = (members(expected), members(actual));
    let missing: Vec<_> = expected.difference(&actual).collect();
    let extra: Vec<_> = actual.difference(&expected).collect();
    assert!(
        missing.is_empty() && extra.is_empty(),
        "{path} differs from the contract\nmissing: {missing:#?}\nextra: {extra:#?}"
    );
}

/// One line for each member, with types but without argument names.
fn members(interface: &Interface<'_>) -> BTreeSet<String> {
    let mut lines = BTreeSet::new();
    for method in interface.methods() {
        let types = |direction| {
            method
                .args()
                .iter()
                .filter(|arg| arg.direction().unwrap_or(ArgDirection::In) == direction)
                .map(|arg| arg.ty().to_string())
                .collect::<String>()
        };
        lines.insert(format!(
            "method {}({}) -> ({})",
            method.name(),
            types(ArgDirection::In),
            types(ArgDirection::Out)
        ));
    }
    for signal in interface.signals() {
        let types: String = signal
            .args()
            .iter()
            .map(|arg| arg.ty().to_string())
            .collect();
        lines.insert(format!("signal {}({types})", signal.name()));
    }
    for property in interface.properties() {
        lines.insert(format!(
            "property {} {} write={}",
            property.name(),
            property.ty(),
            property.access().write()
        ));
    }
    lines
}
