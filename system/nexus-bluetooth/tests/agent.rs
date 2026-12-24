//! Pairing, the agent, the battery and rfkill against the mock in
//! `common/bluez.rs`.
#![allow(clippy::unwrap_used, clippy::expect_used, clippy::panic)]

mod common;

use std::sync::atomic::Ordering;
use std::time::Duration;

use common::bluez::{Ask, Bluez, DEVICE};
use common::{Client, PHONE, assert_error, start, timing};
use nexus_bluetooth::Timing;
use nexus_core::Context;
use nexus_core::testing::{TestBuses, eventually};
use zbus::{Message, ObjectPath};

async fn setup(timing: Timing) -> (TestBuses, Context, Bluez, Client) {
    let buses = TestBuses::start();
    let bluez = Bluez::start(&buses).await;
    let (context, client) = start(&buses, timing).await;
    client.phone_has("paired", false).await;
    eventually("the agent is registered", async || {
        bluez.registrations() == 1
    })
    .await;
    (buses, context, bluez, client)
}

fn device() -> ObjectPath<'static> {
    ObjectPath::try_from(DEVICE).unwrap()
}

#[track_caller]
fn assert_agent_error(result: zbus::Result<Message>, name: &str) {
    match result {
        Err(zbus::Error::MethodError(full, ..)) => {
            assert_eq!(full.as_str(), format!("org.bluez.Error.{name}"));
        }
        other => panic!("expected {name}, got {other:?}"),
    }
}

#[tokio::test]
async fn pairs_after_comparing_codes() {
    let (_buses, _context, bluez, client) = setup(timing()).await;
    bluez.asks(Ask::Confirm(42));
    let (paired, ()) = tokio::join!(client.proxy.pair(PHONE), async {
        client.hears(&["confirm 000042"]).await;
        assert_error(client.proxy.pair(PHONE).await, "Busy");
        client.proxy.answer_pairing(PHONE, true, "").await.unwrap();
    });
    paired.unwrap();
    client.hears(&["confirm 000042", "ended"]).await;
    client.phone_has("paired", true).await;
    client.phone_has("trusted", true).await;
}

#[tokio::test]
async fn a_no_cancels_the_pairing() {
    let (_buses, _context, bluez, client) = setup(timing()).await;
    bluez.asks(Ask::Confirm(123_456));
    let (paired, ()) = tokio::join!(client.proxy.pair(PHONE), async {
        client.hears(&["confirm 123456"]).await;
        client.proxy.answer_pairing(PHONE, false, "").await.unwrap();
    });
    assert_error(paired, "Cancelled");
    client.hears(&["confirm 123456", "ended"]).await;
    client.phone_has("trusted", false).await;
}

#[tokio::test]
async fn takes_codes_from_the_person() {
    let (_buses, _context, bluez, client) = setup(timing()).await;
    bluez.asks(Ask::Passkey(1234));
    let (paired, ()) = tokio::join!(client.proxy.pair(PHONE), async {
        client.hears(&["enter-passkey"]).await;
        let wrong = client.proxy.answer_pairing(PHONE, true, "12x").await;
        assert_error(wrong, "InvalidArgument");
        client
            .proxy
            .answer_pairing(PHONE, true, "001234")
            .await
            .unwrap();
    });
    paired.unwrap();

    bluez.set_device(false, false).await;
    client.phone_has("paired", false).await;
    bluez.asks(Ask::Pin);
    let (paired, ()) = tokio::join!(client.proxy.pair(PHONE), async {
        client.hears(&["enter-passkey", "ended", "enter-pin"]).await;
        client
            .proxy
            .answer_pairing(PHONE, true, "0000")
            .await
            .unwrap();
    });
    paired.unwrap();
    assert_eq!(*bluez.state.pin.lock().unwrap(), "0000");
}

#[tokio::test]
async fn shows_a_code_until_it_is_typed() {
    let (_buses, _context, bluez, client) = setup(timing()).await;
    bluez.asks(Ask::Show(7));
    let (paired, ()) = tokio::join!(client.proxy.pair(PHONE), async {
        client.hears(&["show 000007"]).await;
        bluez.state.typed.notify_one();
    });
    paired.unwrap();
    client.hears(&["show 000007", "ended"]).await;

    bluez.set_device(false, false).await;
    client.phone_has("paired", false).await;
    // Giving up while the code is shown stops the pairing.
    let (paired, ()) = tokio::join!(client.proxy.pair(PHONE), async {
        client.hears(&["show 000007", "ended", "show 000007"]).await;
        client.proxy.answer_pairing(PHONE, false, "").await.unwrap();
    });
    assert_error(paired, "Cancelled");
    client
        .hears(&["show 000007", "ended", "show 000007", "ended"])
        .await;
}

#[tokio::test]
async fn cancels_a_running_pairing_only() {
    let (_buses, _context, bluez, client) = setup(timing()).await;
    bluez.asks(Ask::Confirm(1));
    let (paired, ()) = tokio::join!(client.proxy.pair(PHONE), async {
        client.hears(&["confirm 000001"]).await;
        client.proxy.cancel_pairing(PHONE).await.unwrap();
    });
    assert_error(paired, "Cancelled");
    client.hears(&["confirm 000001", "ended"]).await;

    // Without a pairing, BlueZ would forget the keys of the device.
    bluez.set_device(true, false).await;
    client.phone_has("paired", true).await;
    assert_error(client.proxy.cancel_pairing(PHONE).await, "NotFound");
    client.phone_has("paired", true).await;
}

#[tokio::test]
async fn cancel_keeps_the_keys_of_a_new_pairing() {
    let (_buses, _context, bluez, client) = setup(timing()).await;
    bluez.state.slow.store(true, Ordering::SeqCst);
    let (paired, ()) = tokio::join!(client.proxy.pair(PHONE), async {
        // BlueZ has not replied to Pair yet, but there is nothing to cancel.
        client.phone_has("paired", true).await;
        assert_error(client.proxy.cancel_pairing(PHONE).await, "NotFound");
        bluez.state.services.notify_one();
    });
    paired.unwrap();
    client.phone_has("trusted", true).await;
    client.phone_has("paired", true).await;
}

#[tokio::test]
async fn a_paired_device_only_becomes_trusted() {
    let (_buses, _context, bluez, client) = setup(timing()).await;
    bluez.set_device(true, false).await;
    client.phone_has("paired", true).await;
    client.proxy.pair(PHONE).await.unwrap();
    client.phone_has("trusted", true).await;
    assert_eq!(bluez.state.pairs.load(Ordering::SeqCst), 0);
}

#[tokio::test]
async fn the_address_can_change_during_a_pairing() {
    let (_buses, _context, bluez, client) = setup(timing()).await;
    let real = "11:22:33:44:55:66";
    bluez.asks(Ask::Confirm(3));
    // The client checks that the signals have the address that it knows.
    let (paired, ()) = tokio::join!(client.proxy.pair(PHONE), async {
        client.hears(&["confirm 000003"]).await;
        bluez.set_address(real).await;
        eventually("the new address", async || client.phone().await.is_none()).await;
        assert_error(client.proxy.pair(real).await, "Busy");
        client.proxy.answer_pairing(PHONE, true, "").await.unwrap();
    });
    paired.unwrap();
    client.hears(&["confirm 000003", "ended"]).await;
    let devices = client.proxy.devices().await.unwrap();
    assert_eq!(devices[0]["address"], nexus_core::dict::value(real));
    // Both still mean this device.
    client.proxy.pair(PHONE).await.unwrap();
    client.proxy.pair(real).await.unwrap();
    assert_eq!(bluez.state.pairs.load(Ordering::SeqCst), 1);
}

#[tokio::test]
async fn keeps_trying_until_bluez_works() {
    let buses = TestBuses::start();
    let bluez = Bluez::start_broken(&buses).await;
    bluez.state.refusals.store(7, Ordering::SeqCst);
    bluez.take_name().await;
    let (_context, client) = start(&buses, timing()).await;
    eventually("many failures", async || {
        bluez.state.broken.load(Ordering::SeqCst) >= 7
    })
    .await;
    assert!(!client.proxy.available().await.unwrap());
    bluez.repair().await;
    client.phone_has("paired", false).await;
    eventually("the agent is registered", async || {
        bluez.registrations() == 1
    })
    .await;
    assert_eq!(bluez.state.refusals.load(Ordering::SeqCst), 0);
}

#[tokio::test]
async fn a_switch_that_does_not_move_is_a_failure() {
    let (_buses, _context, bluez, client) = setup(timing()).await;
    bluez.state.stuck.store(true, Ordering::SeqCst);
    assert_error(client.proxy.set_enabled(false).await, "Failed");
    assert!(client.proxy.enabled().await.unwrap());
}

#[tokio::test]
async fn incoming_pairing_needs_an_answer() {
    let short = Timing {
        answer: Duration::from_millis(150),
        ..timing()
    };
    let (_buses, _context, bluez, client) = setup(short).await;
    // Nobody answers.
    let reply = bluez.agent("RequestAuthorization", &(device(),)).await;
    assert_agent_error(reply, "Canceled");
    let reply = bluez.agent("AuthorizeService", &(device(), "uuid")).await;
    assert_agent_error(reply, "Canceled");
    client
        .hears(&["authorize", "ended", "authorize", "ended"])
        .await;
}

#[tokio::test]
async fn incoming_pairing_follows_the_answer() {
    let (_buses, _context, bluez, client) = setup(timing()).await;
    let confirm = (device(), 5u32);
    let (reply, ()) = tokio::join!(bluez.agent("RequestConfirmation", &confirm), async {
        client.hears(&["confirm 000005"]).await;
        client.proxy.answer_pairing(PHONE, true, "").await.unwrap();
    });
    reply.unwrap();
    let authorize = (device(),);
    let (reply, ()) = tokio::join!(bluez.agent("RequestAuthorization", &authorize), async {
        client
            .hears(&["confirm 000005", "ended", "authorize"])
            .await;
        client.proxy.answer_pairing(PHONE, false, "").await.unwrap();
    });
    assert_agent_error(reply, "Rejected");
    // Only the person's own pairing makes a device trusted.
    client.phone_has("trusted", false).await;
}

#[tokio::test]
async fn an_incoming_code_disappears_with_the_device() {
    let (_buses, _context, bluez, client) = setup(timing()).await;
    bluez.set_device(false, true).await;
    client.phone_has("connected", true).await;
    let show = (device(), 9u32, 0u16);
    bluez.agent("DisplayPasskey", &show).await.unwrap();
    client.hears(&["show 000009"]).await;
    // Refusing it hangs up, because BlueZ has no other way.
    client.proxy.answer_pairing(PHONE, false, "").await.unwrap();
    client.hears(&["show 000009", "ended"]).await;
    client.phone_has("connected", false).await;
}

#[tokio::test]
async fn trusted_devices_may_use_services() {
    let (_buses, _context, bluez, client) = setup(timing()).await;
    client.proxy.pair(PHONE).await.unwrap();
    client.phone_has("trusted", true).await;
    bluez
        .agent("AuthorizeService", &(device(), "uuid"))
        .await
        .unwrap();
    assert!(client.heard().is_empty());
}

#[tokio::test]
async fn only_bluez_may_call_the_agent() {
    let (buses, _context, bluez, client) = setup(timing()).await;
    let (name, path) = bluez.state.agent.lock().unwrap().clone().unwrap();
    let stranger = buses.system_client().await;
    let reply = stranger
        .call_method(
            Some(name.as_str()),
            &path,
            Some("org.bluez.Agent1"),
            "RequestAuthorization",
            &(device(),),
        )
        .await;
    assert_agent_error(reply, "Rejected");
    let odd = ObjectPath::try_from("/org/bluez/hci0/other").unwrap();
    let reply = bluez.agent("RequestAuthorization", &(odd,)).await;
    assert_agent_error(reply, "Rejected");
    assert!(client.heard().is_empty());
}

#[tokio::test]
async fn bluez_restarts_while_a_question_is_open() {
    let (buses, _context, bluez, client) = setup(timing()).await;
    bluez.asks(Ask::Confirm(77));
    let ((), paired) = tokio::join!(
        async {
            client.hears(&["confirm 000077"]).await;
            bluez.stop().await;
        },
        client.proxy.pair(PHONE)
    );
    // Which one BlueZ sends first is up to it.
    assert!(paired.is_err());
    client.hears(&["confirm 000077", "ended"]).await;
    client.available(false).await;

    let bluez = Bluez::start(&buses).await;
    client.phone_has("paired", false).await;
    eventually("the agent is registered again", async || {
        bluez.registrations() == 1
    })
    .await;
    assert_eq!(bluez.state.default_requests.load(Ordering::SeqCst), 0);
    bluez.asks(Ask::Confirm(78));
    let (paired, ()) = tokio::join!(client.proxy.pair(PHONE), async {
        client
            .hears(&["confirm 000077", "ended", "confirm 000078"])
            .await;
        // A yes right after the old question ended could be meant for that.
        eventually("the answer counts", async || {
            match client.proxy.answer_pairing(PHONE, true, "").await {
                Ok(()) => true,
                busy => {
                    assert_error(busy, "Busy");
                    false
                }
            }
        })
        .await;
    });
    paired.unwrap();
}

#[tokio::test]
async fn registers_again_after_a_release() {
    let (_buses, _context, bluez, _client) = setup(timing()).await;
    let agent = bluez.state.agent.lock().unwrap().take().unwrap();
    let call = bluez.connection.call_method(
        Some(agent.0.as_str()),
        &agent.1,
        Some("org.bluez.Agent1"),
        "Release",
        &(),
    );
    call.await.unwrap();
    eventually("a second registration", async || bluez.registrations() == 2).await;
}

#[tokio::test]
async fn follows_the_battery() {
    let (_buses, _context, bluez, client) = setup(timing()).await;
    client.phone_has("battery", -1i32).await;
    bluez.add_battery().await;
    client.phone_has("battery", 73i32).await;
    bluez.remove_battery().await;
    client.phone_has("battery", -1i32).await;
}

#[tokio::test]
async fn explains_a_blocked_adapter() {
    let (_buses, _context, bluez, client) = setup(timing()).await;
    client.proxy.set_enabled(false).await.unwrap();
    assert!(!client.proxy.enabled().await.unwrap());
    // BlueZ says only that it failed.
    let result = client.proxy.set_discoverable(true).await;
    assert_error(result, "NotAvailable");
    bluez.state.blocked.store(true, Ordering::SeqCst);
    let text = assert_error(client.proxy.set_enabled(true).await, "Failed");
    assert!(text.contains("rfkill"), "{text}");
    assert!(client.proxy.available().await.unwrap());
    assert!(!client.proxy.enabled().await.unwrap());
}
