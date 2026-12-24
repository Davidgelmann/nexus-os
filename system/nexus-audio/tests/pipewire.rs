//! Tests against real daemons. The devices are null sinks: this shows what the
//! sound server does, not what a sound card does.
#![allow(clippy::unwrap_used, clippy::expect_used, clippy::panic)]

mod support;

use std::cell::RefCell;
use std::time::Duration;

use futures_util::StreamExt;
use futures_util::future::join_all;
use nexus_core::testing::{TestBuses, assert_contract, eventually};
use nexus_core::{Dict, Error};
use support::{AudioProxy, SoundServer, find, flag, fraction, number, refusal, text};
use zbus::proxy::CacheProperties;

const CONTRACT: &str = include_str!("../../interfaces/io.github.davidgelmann.Nexus1.Audio.xml");

/// The service with a client that reads each property from the bus.
async fn service(buses: &TestBuses, server: &SoundServer) -> AudioProxy<'static> {
    let context = buses.context().await;
    nexus_audio::start_with(&context, Some(server.address()))
        .await
        .unwrap();
    let client = buses.client().await;
    // `context` already owns the name. zbus drops calls that arrive before its
    // object server listens, so the first one may stay without an answer.
    let peer = zbus::fdo::PeerProxy::builder(&client)
        .destination("io.github.davidgelmann.Nexus1")
        .path("/io/github/davidgelmann/Nexus1/Audio")
        .build()
        .await
        .unwrap();
    eventually("the service answers", async || {
        let answer = tokio::time::timeout(Duration::from_millis(200), peer.ping()).await;
        matches!(answer, Ok(Ok(())))
    })
    .await;
    AudioProxy::builder(&client)
        .cache_properties(CacheProperties::No)
        .build()
        .await
        .unwrap()
}

/// A running server with the default output "speaker", the output "headset"
/// and the default input "mic", all known to the service.
async fn setup() -> (TestBuses, SoundServer, AudioProxy<'static>) {
    let buses = TestBuses::start();
    let mut server = SoundServer::new(&buses);
    server.start().await;
    add_devices(&server).await;
    let audio = service(&buses, &server).await;
    ready(&audio).await;
    (buses, server, audio)
}

async fn add_devices(server: &SoundServer) {
    server.add_output("speaker", "Küche ♫");
    server.add_output("headset", "Headset");
    server.add_input("mic", "Microphone");
    // The modules load before their devices are there.
    eventually("the devices exist", async || {
        server.try_pactl(&["set-default-sink", "speaker"]).is_some()
            && server.try_pactl(&["set-default-source", "mic"]).is_some()
            && server.try_pactl(&["get-sink-volume", "headset"]).is_some()
    })
    .await;
}

async fn percents(server: &SoundServer, expected: [&str; 2]) {
    eventually("the server has the volume", async || {
        server.percents("speaker") == expected
    })
    .await;
}

async fn ready(audio: &AudioProxy<'_>) {
    eventually("the service knows the devices", async || {
        default(&audio.outputs().await.unwrap()) == "speaker"
            && default(&audio.inputs().await.unwrap()) == "mic"
    })
    .await;
}

fn default(devices: &[Dict]) -> String {
    let default = devices.iter().find(|device| flag(device, "default"));
    default
        .map(|device| text(device, "name"))
        .unwrap_or_default()
}

fn names(devices: &[Dict]) -> Vec<String> {
    let mut names: Vec<_> = devices.iter().map(|device| text(device, "name")).collect();
    names.sort();
    names
}

#[tokio::test]
async fn waits_for_the_server() {
    let buses = TestBuses::start();
    let mut server = SoundServer::new(&buses);
    let audio = service(&buses, &server).await;
    assert_contract(
        &buses.client().await,
        "io.github.davidgelmann.Nexus1",
        "/io/github/davidgelmann/Nexus1/Audio",
        CONTRACT,
    )
    .await;
    assert!(!audio.available().await.unwrap());
    assert!(audio.outputs().await.unwrap().is_empty());
    for result in [
        refusal(audio.set_volume(0.5).await),
        refusal(audio.set_input_muted(true).await),
        audio.set_default("output", "speaker").await,
        audio.set_volume_of("output", 1, 0.5).await,
        audio.move_stream("playback", 1, "speaker").await,
    ] {
        assert!(matches!(result, Err(Error::NotAvailable(_))), "{result:?}");
    }

    server.start().await;
    eventually("the server is found", async || {
        audio.available().await.unwrap()
    })
    .await;
    // Only the dummy output exists, which is not a device.
    assert!(audio.outputs().await.unwrap().is_empty());
    assert!(audio.inputs().await.unwrap().is_empty());
    let result = refusal(audio.set_volume(0.5).await);
    assert!(matches!(result, Err(Error::NotAvailable(_))), "{result:?}");
}

#[tokio::test]
async fn lists_devices_and_changes_the_default() {
    let (_buses, server, audio) = setup().await;
    let outputs = audio.outputs().await.unwrap();
    assert_eq!(names(&outputs), ["headset", "speaker"]);
    let speaker = find(&outputs, "name", "speaker").unwrap();
    assert_eq!(text(&speaker, "description"), "Küche ♫");
    assert_eq!(fraction(&speaker, "volume"), 1.0);
    assert!(!flag(&speaker, "muted"));
    // Every null sink has a monitor, but the microphone is the only input.
    assert_eq!(names(&audio.inputs().await.unwrap()), ["mic"]);

    audio.set_default("output", "headset").await.unwrap();
    eventually("the default changes", async || {
        default(&audio.outputs().await.unwrap()) == "headset"
    })
    .await;
    assert_eq!(server.pactl(&["get-default-sink"]).trim(), "headset");

    server.pactl(&["set-sink-volume", "speaker", "40%"]);
    server.pactl(&["set-default-sink", "speaker"]);
    eventually("the volume is that of the new default", async || {
        (audio.volume().await.unwrap() - 0.4).abs() < 0.001
    })
    .await;

    for (kind, name) in [
        ("output", "nothing"),
        ("output", "mic"),
        ("output", "--help"),
        ("input", "speaker.monitor"),
    ] {
        let result = audio.set_default(kind, name).await;
        assert!(matches!(result, Err(Error::NotFound(_))), "{result:?}");
    }
    let result = audio.set_default("playback", "speaker").await;
    assert!(matches!(result, Err(Error::InvalidArgument(_))));

    // A device that is unplugged.
    server.pactl(&["unload-module", "module-null-sink"]);
    eventually("the devices are gone", async || {
        audio.outputs().await.unwrap().is_empty() && audio.inputs().await.unwrap().is_empty()
    })
    .await;
    assert_eq!(audio.volume().await.unwrap(), 0.0);
}

#[tokio::test]
async fn sets_volume_and_keeps_the_balance() {
    let (_buses, server, audio) = setup().await;
    server.pactl(&["set-sink-volume", "speaker", "100%", "50%"]);
    server.pactl(&["set-sink-volume", "headset", "80%"]);
    eventually("the other volume arrives", async || {
        let outputs = audio.outputs().await.unwrap();
        fraction(&find(&outputs, "name", "headset").unwrap(), "volume") < 0.81
    })
    .await;
    let speaker = find(&audio.outputs().await.unwrap(), "name", "speaker").unwrap();
    let id = number(&speaker, "id");

    audio.set_volume_of("output", id, 0.5).await.unwrap();
    percents(&server, ["50%", "25%"]).await;
    audio.set_volume_of("output", id, 0.0).await.unwrap();
    percents(&server, ["0%", "0%"]).await;
    // The server has reported the silence before the next change.
    server.pactl(&["set-sink-mute", "speaker", "1"]);
    eventually("the mute arrives", async || audio.muted().await.unwrap()).await;
    audio.set_volume_of("output", id, 1.5).await.unwrap();
    percents(&server, ["150%", "75%"]).await;
    assert_eq!(server.percents("headset"), ["80%", "80%"]);

    audio.set_muted(false).await.unwrap();
    assert!(!audio.muted().await.unwrap());
    eventually("the server is not muted", async || {
        server.pactl(&["get-sink-mute", "speaker"]).trim() == "Mute: no"
    })
    .await;

    audio.set_input_volume(0.3).await.unwrap();
    audio.set_input_muted(true).await.unwrap();
    assert!((audio.input_volume().await.unwrap() - 0.3).abs() < 0.001);
    eventually("the input changes", async || {
        server.pactl(&["get-source-volume", "mic"]).contains(" 30%")
            && server.pactl(&["get-source-mute", "mic"]).trim() == "Mute: yes"
    })
    .await;
    // The same ID is a monitor here, which clients cannot see.
    let result = audio.set_volume_of("input", id, 0.5).await;
    assert!(matches!(result, Err(Error::NotFound(_))), "{result:?}");
}

#[tokio::test]
async fn rejects_bad_requests() {
    let (_buses, server, audio) = setup().await;
    let speaker = find(&audio.outputs().await.unwrap(), "name", "speaker").unwrap();
    let id = number(&speaker, "id");
    for volume in [f64::NAN, f64::INFINITY, -0.1, 1.6] {
        for result in [
            refusal(audio.set_volume(volume).await),
            refusal(audio.set_input_volume(volume).await),
            audio.set_volume_of("output", id, volume).await,
        ] {
            assert!(
                matches!(result, Err(Error::InvalidArgument(_))),
                "{result:?}"
            );
        }
    }
    let result = audio.set_volume_of("speaker", id, 0.5).await;
    assert!(matches!(result, Err(Error::InvalidArgument(_))));
    let result = audio.set_muted_of("output", 999_999, true).await;
    assert!(matches!(result, Err(Error::NotFound(_))));
    let result = audio.move_stream("playback", 999_999, "speaker").await;
    assert!(matches!(result, Err(Error::NotFound(_))));
    assert_eq!(server.percents("speaker"), ["100%", "100%"]);
}

/// A slider sends without waiting for answers.
#[tokio::test(flavor = "multi_thread", worker_threads = 4)]
async fn the_last_of_many_volumes_wins() {
    let (buses, server, audio) = setup().await;
    let cached = AudioProxy::builder(&buses.client().await)
        .cache_properties(CacheProperties::Yes)
        .build()
        .await
        .unwrap();
    let mut changes = cached.receive_volume_changed().await;
    let speaker = find(&audio.outputs().await.unwrap(), "name", "speaker").unwrap();
    let id = number(&speaker, "id");
    for last in [0.25, 0.75] {
        let steps = (0..300).map(|step| f64::from(step) / 300.0).chain([last]);
        let properties = steps.clone().map(|volume| audio.set_volume(volume));
        for result in join_all(properties).await {
            result.unwrap();
        }
        assert_eq!(audio.volume().await.unwrap(), last);
        let percent = format!("{}%", last * 100.0);
        percents(&server, [&percent, &percent]).await;

        let methods = steps.map(|volume| audio.set_volume_of("output", id, 1.0 - volume));
        for result in join_all(methods).await {
            result.unwrap();
        }
        let percent = format!("{}%", (1.0 - last) * 100.0);
        percents(&server, [&percent, &percent]).await;
        eventually("the property follows", async || {
            audio.volume().await.unwrap() == 1.0 - last
        })
        .await;
    }
    // The announced values end with the same volume.
    let announced = async { while changes.next().await.unwrap().get().await.unwrap() != 0.25 {} };
    tokio::time::timeout(Duration::from_secs(10), announced)
        .await
        .unwrap();
    assert_eq!(cached.cached_volume().unwrap(), Some(0.25));
}

#[tokio::test]
async fn announces_only_changes() {
    let (buses, server, audio) = setup().await;
    let client = buses.client().await;
    let properties = zbus::fdo::PropertiesProxy::builder(&client)
        .destination("io.github.davidgelmann.Nexus1")
        .path("/io/github/davidgelmann/Nexus1/Audio")
        .build()
        .await
        .unwrap();
    let mut signals = properties.receive_properties_changed().await.unwrap();
    // The server reports this twice, but nothing that clients see changes.
    server.pactl(&["suspend-sink", "headset", "1"]);
    server.pactl(&["suspend-sink", "headset", "0"]);
    server.pactl(&["set-sink-volume", "headset", "100%"]);
    server.pactl(&["set-sink-volume", "speaker", "20%"]);
    let signal = tokio::time::timeout(Duration::from_secs(10), signals.next())
        .await
        .unwrap()
        .unwrap();
    let arguments = signal.args().unwrap();
    let mut changed: Vec<_> = arguments.changed_properties().keys().copied().collect();
    changed.sort_unstable();
    assert_eq!(changed, ["Outputs", "Volume"]);
    assert!((audio.volume().await.unwrap() - 0.2).abs() < 0.001);
}

#[tokio::test]
async fn controls_streams() {
    let (_buses, server, audio) = setup().await;
    let _player = server.spawn(
        "pacat",
        &[
            "--playback",
            "--client-name=Player",
            "--stream-name=Tür ♫",
            "--property=application.icon_name=multimedia-player",
            "/dev/zero",
        ],
    );
    let _recorder = server.spawn(
        "pacat",
        &["--record", "--client-name=Recorder", "/dev/null"],
    );
    // A program that uses PipeWire itself, without the PulseAudio interface.
    let _native = server.spawn("pw-play", &["--raw", "/dev/zero"]);
    let _meter = PeakMeter::start(server.address());
    server.pactl(&[
        "load-module",
        "module-loopback",
        "source=mic",
        "sink=headset",
    ]);
    eventually("the server has all streams", async || {
        let inputs = server.pactl(&["list", "sink-inputs"]);
        let outputs = server.pactl(&["list", "source-outputs"]);
        inputs.matches("Sink Input #").count() == 3
            && outputs.matches("Source Output #").count() == 3
    })
    .await;
    let last = RefCell::new(Vec::new());
    eventually(
        "the service knows the streams of the programs",
        async || {
            let streams = audio.streams().await.unwrap();
            let ready = streams
                .iter()
                .all(|stream| !text(stream, "device").is_empty());
            last.replace(streams);
            ready && last.borrow().len() >= 3
        },
    )
    .await;
    let streams = last.take();
    let mut applications: Vec<_> = streams.iter().map(|s| text(s, "application")).collect();
    applications.sort();
    // Neither the loopback nor the level meter.
    assert_eq!(applications, ["Player", "Recorder", "pw-play"]);

    let player = find(&streams, "application", "Player").unwrap();
    assert_eq!(text(&player, "title"), "Tür ♫");
    assert_eq!(text(&player, "icon"), "multimedia-player");
    assert_eq!(text(&player, "direction"), "playback");
    assert_eq!(text(&player, "device"), "speaker");
    let recorder = find(&streams, "application", "Recorder").unwrap();
    assert_eq!(text(&recorder, "direction"), "capture");
    assert_eq!(text(&recorder, "device"), "mic");

    let id = number(&player, "id");
    audio.set_volume_of("playback", id, 0.5).await.unwrap();
    audio.set_muted_of("playback", id, true).await.unwrap();
    audio.move_stream("playback", id, "headset").await.unwrap();
    let recorder = number(&recorder, "id");
    audio
        .set_volume_of("capture", recorder, 0.25)
        .await
        .unwrap();
    eventually("the changes of the streams arrive", async || {
        let streams = audio.streams().await.unwrap();
        let player = find(&streams, "application", "Player").unwrap();
        let recorder = find(&streams, "application", "Recorder").unwrap();
        fraction(&player, "volume") == 0.5
            && flag(&player, "muted")
            && text(&player, "device") == "headset"
            && fraction(&recorder, "volume") == 0.25
    })
    .await;
    let inputs = server.pactl(&["list", "sink-inputs"]);
    assert!(
        inputs.contains(" 50% ") && inputs.contains("Mute: yes"),
        "{inputs}"
    );
    assert_eq!(server.percents("speaker"), ["100%", "100%"]);

    let result = audio.move_stream("playback", id, "mic").await;
    assert!(matches!(result, Err(Error::NotFound(_))));
    // The IDs of both directions are separate.
    let result = audio.set_muted_of("capture", id, true).await;
    assert!(matches!(result, Err(Error::NotFound(_))));

    drop(_player);
    eventually("the stream ends", async || {
        let streams = audio.streams().await.unwrap();
        find(&streams, "application", "Player").is_none()
    })
    .await;
}

#[tokio::test]
async fn survives_a_restart_of_the_server() {
    let (_buses, mut server, audio) = setup().await;
    for _ in 0..2 {
        server.stop();
        eventually("the server is gone", async || {
            !audio.available().await.unwrap()
        })
        .await;
        assert!(audio.outputs().await.unwrap().is_empty());
        assert_eq!(audio.volume().await.unwrap(), 0.0);

        server.start().await;
        add_devices(&server).await;
        ready(&audio).await;
        assert!(audio.available().await.unwrap());
        audio.set_volume(0.5).await.unwrap();
        percents(&server, ["50%", "50%"]).await;
        server.pactl(&["set-sink-volume", "speaker", "70%"]);
        eventually("events arrive again", async || {
            (audio.volume().await.unwrap() - 0.7).abs() < 0.001
        })
        .await;
    }
}

#[tokio::test]
async fn gives_up_on_a_server_that_hangs() {
    let (_buses, server, audio) = setup().await;
    let speaker = find(&audio.outputs().await.unwrap(), "name", "speaker").unwrap();
    let id = number(&speaker, "id");
    server.freeze();
    // Clients do not wait for the server, neither to write nor to read.
    // Waiting would take three seconds each time.
    let requests = async {
        for step in 0..10 {
            let volume = f64::from(step) / 10.0;
            audio.set_volume_of("output", id, volume).await.unwrap();
            audio.set_volume(volume).await.unwrap();
            assert!((audio.volume().await.unwrap() - volume).abs() < 0.001);
        }
    };
    tokio::time::timeout(Duration::from_secs(2), requests)
        .await
        .unwrap();
    eventually("the server counts as gone", async || {
        !audio.available().await.unwrap()
    })
    .await;
}

/// Records peaks of the default output, as volume controls do.
struct PeakMeter {
    /// The thread ends when this is dropped.
    _stop: std::sync::mpsc::Sender<()>,
}

impl PeakMeter {
    fn start(server: String) -> Self {
        use libpulse_binding::context::{Context, FlagSet, State};
        use libpulse_binding::mainloop::standard::Mainloop;
        use libpulse_binding::sample::{Format, Spec};
        use libpulse_binding::stream::{FlagSet as StreamFlags, Stream};
        use libpulse_binding::time::MicroSeconds;

        let (stop, stopped) = std::sync::mpsc::channel();
        std::thread::spawn(move || {
            let mut mainloop = Mainloop::new().unwrap();
            let mut context = Context::new(&mainloop, "Meter").unwrap();
            context
                .connect(Some(&server), FlagSet::NOAUTOSPAWN, None)
                .unwrap();
            while context.get_state() != State::Ready {
                mainloop.iterate(true);
            }
            let spec = Spec {
                format: Format::FLOAT32NE,
                rate: 25,
                channels: 1,
            };
            let mut stream = Stream::new(&mut context, "Peak detect", &spec, None).unwrap();
            stream
                .connect_record(
                    Some("speaker.monitor"),
                    None,
                    StreamFlags::PEAK_DETECT | StreamFlags::ADJUST_LATENCY,
                )
                .unwrap();
            while stopped.try_recv() == Err(std::sync::mpsc::TryRecvError::Empty) {
                mainloop.prepare(Some(MicroSeconds(50_000))).unwrap();
                mainloop.poll().unwrap();
                mainloop.dispatch().unwrap();
            }
        });
        Self { _stop: stop }
    }
}
