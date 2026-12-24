# Hardware tests

The automated tests use mock objects, containers and a virtual machine. They
cannot show that a real radio, battery or graphics card works. This list is for a
person with a real computer. **Nobody has worked through it yet.**

## Before you start

- Use a spare computer, or one with a complete backup. Some steps change drivers
  and packages, suspend the computer or restart it.
- There is no NEXUS OS image to download, but you can
  [build one](BUILDING.md#the-bootable-image). Read
  [INSTALLATION.md](INSTALLATION.md#rules-for-testing) before you start it on a
  real computer. The live session is enough for sections 1 to 6, except for
  drivers and restarts. Everything else needs an installed system.
- Without the image, install Kubuntu or Ubuntu 26.04, then build the packages
  (see [BUILDING.md](BUILDING.md)) and install them:

  ```sh
  sudo apt install ./build/packages/nexus-services_*.deb ./build/packages/nexus-recovery_*.deb
  ```

  Log out and in again. The defaults of NEXUS OS for games are then missing, so
  say in the result sheet which way you chose.
- Work in a terminal of the graphical session, not over SSH, so that password
  windows can appear.
- The snapshot tests need the disk layout of the NEXUS OS installer. Skip them on
  any other installation, where `Supported` is false.

Paste this into the terminal once. It gives short commands for the services:

```sh
N=io.github.davidgelmann.Nexus1
P=/io/github/davidgelmann/Nexus1
get()  { busctl --user get-property $N $P/$1 $N.$1 "${@:2}"; }
set_() { busctl --user set-property $N $P/$1 $N.$1 "${@:2}"; }
call() { busctl --user --timeout=600 call $N $P/$1 $N.$1 "${@:2}"; }
watch_() { busctl --user monitor $N; }
```

Leave `watch_` running in a second terminal, after pasting the lines there too.
It shows changes, progress and the end of each job.

## Result sheet

Copy this for each computer. Write `pass`, `fail` or `not present` for each step
below, and what you saw for each failure.

```text
Computer:            (vendor and model)
Processor, graphics:
Wi-Fi, Bluetooth:
Firmware:            UEFI or BIOS, Secure Boot on or off
System:              (cat /etc/os-release, uname -r)
NEXUS version:       (dpkg-query -W nexus-services nexus-recovery)
Date, tester:
```

For a failure, add the log: `journalctl --user -b -u nexus-services`. It can hold
names of networks and devices, so read it before you publish it. Do not publish
serial numbers, hardware addresses or passwords.

## 1. Start

- [ ] `systemctl --user status nexus-services` after `get Hardware Summary` says
      `active (running)`.
- [ ] After 10 minutes without use, `systemctl --user show -P CPUUsageNSec
      nexus-services` hardly grows from one minute to the next.
- [ ] Log out and in. The services answer again.

## 2. Hardware and drivers

- [ ] `get Hardware Summary`: vendor, model, processor and memory are right.
- [ ] `get Hardware Devices`: graphics, network, sound and storage are there, with
      names. Each working device has a driver.
- [ ] Plug in a USB device, `call Hardware Refresh`: the device is listed.
- [ ] `call Hardware ListDrivers`: compare with `ubuntu-drivers devices`.
- [ ] NVIDIA graphics only: `call Hardware InstallDriver s PACKAGE` with the
      recommended package. A password window appears, the job ends with success,
      and after a restart `nvidia-smi` shows the card.
- [ ] The same with Secure Boot on. The desktop still starts.

## 3. Wi-Fi and network

- [ ] `get Network AccessPoints` lists your networks once each, with a plausible
      strength.
- [ ] Join a WPA2 or WPA3 network. This keeps the password out of the shell's
      history, but other programs of yours can see it for a moment:

      ```sh
      read -rs PASSWORD; call Network ConnectWifi ssb "NETWORK NAME" "$PASSWORD" false; unset PASSWORD
      ```

      The command returns when the connection works. `get Network State` says
      `connected`.
- [ ] A wrong password for a new network gives `InvalidArgument`, and no profile
      stays in `get Network Connections`.
- [ ] A hidden network, with `true` at the end.
- [ ] A phone's hotspot, and a network with a sign-in page: `get Network
      Connectivity` says `portal`.
- [ ] `set_ Network WifiEnabled b false`, then `true`: it connects again by itself.
- [ ] Walk away until the signal is lost, then come back.
- [ ] Plug in a network cable: `get Network PrimaryType` changes to `ethernet`.
- [ ] Suspend and wake: the connection returns within 30 seconds.

## 4. Bluetooth

- [ ] `call Bluetooth StartDiscovery`: a device in pairing mode appears in `get
      Bluetooth Devices`.
- [ ] Pair headphones: `call Bluetooth Pair s ADDRESS`. Sound comes out of them,
      and `get Audio Outputs` lists them.
- [ ] Pair a keyboard. `watch_` shows `PairingRequested` with a code. Type it on
      the keyboard and press Enter.
- [ ] Pair a phone. Compare the codes, then `call Bluetooth AnswerPairing sbs
      ADDRESS true ""` within 55 seconds.
- [ ] Refuse a pairing with `false`. Both sides say that it failed.
- [ ] Turn a paired device off and on: `connected` follows.
- [ ] Battery level: compare with what the device or its application says.
- [ ] `set_ Bluetooth Enabled b false`, then `true`. Also with airplane mode or a
      hardware switch: a message names `rfkill`.
- [ ] `call Bluetooth Remove s ADDRESS`: the device has to be paired again.

## 5. Sound

- [ ] `get Audio Outputs` and `get Audio Inputs` match the computer.
- [ ] `set_ Audio Volume d 0.3`: the sound is quieter at once. Volume keys change
      `get Audio Volume`.
- [ ] `set_ Audio Muted b true`, then `false`.
- [ ] Plug in headphones: sound moves there and back.
- [ ] HDMI or DisplayPort sound: choose it with `call Audio SetDefault ss output
      NAME`.
- [ ] Record from the microphone. `set_ Audio InputMuted b true` gives silence.
- [ ] Restart the sound server with `systemctl --user restart pipewire
      pipewire-pulse wireplumber`: `get Audio Available` is true again within 10
      seconds.

## 6. Power

- [ ] Laptop: `get Power Percentage` and `State` match the desktop's display.
      Unplug and plug in the charger: both follow within a few seconds.
- [ ] After 10 minutes on battery, `SecondsToEmpty` is plausible.
- [ ] A wireless mouse or headset appears in `get Power Devices`.
- [ ] `get Power Profiles`, then `set_ Power Profile s power-saver` and back.
- [ ] `set_ Power Brightness d 0.5`, then `0`: the screen is darkest but still
      readable. Brightness keys change `get Power Brightness`.
- [ ] A laptop with two graphics cards: the right screen changes.
- [ ] `get Power Actions` lists what works here.
- [ ] Save your work. `call Power Perform s suspend`: the computer sleeps, and
      after waking everything in this list still answers. Do this five times.
- [ ] `hibernate`, if it is listed. Then `reboot` and `power-off`.

## 7. Updates

- [ ] `call Updates Check`: a job ends with success. `get Updates Updates` matches
      `apt list --upgradable`. Phased updates can differ.
- [ ] `call Updates PrepareOffline`: a password window appears. `get Updates
      OfflinePrepared` is true.
- [ ] Restart: the updates are installed before the desktop appears.
- [ ] Turn the network off during `Check` or `PrepareOffline`: the job fails with a
      message, and a new try with the network on works.
- [ ] After a kernel update, `get Updates RebootRequired` is true. After a restart
      it is false.
- [ ] After two days of use, `/var/log/unattended-upgrades` shows runs.

## 8. Flatpak

- [ ] `get Flatpak Remotes` lists Flathub.
- [ ] `call Flatpak Refresh`, then `call Flatpak Search su "calculator" 10`.
- [ ] `call Flatpak Install ss flathub REF` with a ref from the results. Progress
      appears, and the application starts from the menu.
- [ ] Cancel a large installation with `call Flatpak CancelJob s JOB`.
- [ ] `call Flatpak Uninstall sb REF true`: the application and its folder in
      `~/.var/app` are gone.

## 9. Snapshots and restore

Only with the disk layout of the NEXUS OS installer. Back up first.

```sh
R=io.github.davidgelmann.NexusRecovery1
rget()  { busctl --system get-property $R /io/github/davidgelmann/NexusRecovery1 $R "$@"; }
rcall() { busctl --system --timeout=600 call $R /io/github/davidgelmann/NexusRecovery1 $R "$@"; }
```

- [ ] `rget Supported` is true.
- [ ] Installing a package with APT adds a snapshot of the kind `update` to
      `rget Snapshots`.
- [ ] Note the ID. Put a file in your home folder and a second one in `/etc`.
      `rcall RestoreSnapshot s ID`, then restart. The file in `/etc` is gone, and
      the one in your home folder is still there.
- [ ] The boot menu has `System snapshots`. An entry starts a working desktop.
- [ ] `rcall CreateSnapshot s "before the test"`. Then break the system on purpose:
      `sudo rm /boot/initrd.img-*`, and restart. It does not start. Start the newest snapshot from the boot menu, restore it and
      restart: the system works again.
- [ ] The same on a computer with BIOS, with an encrypted disk, and with Secure
      Boot.

## 10. Games

[GAMING.md](GAMING.md) explains the terms. Do section 2 first, because games need
the right graphics driver. Steam needs an installed system and an account.

Checks and installation:

- [ ] `call Gaming Refresh`, then `get Gaming Available` is true and `get Gaming
      Checks` lists ten checks. Open the Gaming page in the Control Center: it
      says the same.
- [ ] `get Gaming Graphics`: every graphics chip is there with its driver. Compare
      `vulkan` with `vulkaninfo --summary`. `software` is false.
- [ ] NVIDIA before the driver is installed: the check `graphics-driver` says
      `advice` and `install-driver`. After the driver and a restart it is `good`.
- [ ] `ls -l /dev/ntsync` shows the device, and the check `ntsync` is `good`.
- [ ] `dpkg --print-foreign-architectures` says `i386`.
- [ ] `call Gaming ListMissing`, then `call Gaming Install`. A password window
      appears, `watch_` shows progress, and the job ends with success. No package
      was removed: look at the end of `/var/log/apt/history.log`.
- [ ] `call Gaming ListMissing` is empty now, and `get Gaming Steam` says
      `package`. NVIDIA only: `dpkg-query -W 'libnvidia-gl-*'` shows the same
      version for `amd64` and `i386`.
- [ ] Refuse the password window once: the job ends with an error, and
      nothing was installed.
- [ ] Update the NVIDIA driver without a restart: a check asks for the restart.

Steam:

- [ ] Steam starts from the Gaming page, downloads itself and shows the login.
- [ ] A Linux game starts, with sound.
- [ ] A Windows game with 64 bits starts with Proton.
- [ ] A 32-bit Windows game starts, for example an old one with Direct3D 9.
- [ ] While a Windows game runs, `sudo lsof /dev/ntsync` lists it.
- [ ] A controller works with a cable and with Bluetooth.
- [ ] Suspend and wake with a game open: it continues.
- [ ] With Secure Boot on, everything above still works.

@@NG@@
Fill in a [test sheet](GAMING.md#nexus-test-sheet) for each game.

## Coverage wanted

One computer cannot cover everything. These are the most useful:

| | At least |
| --- | --- |
| Graphics | Intel, AMD, NVIDIA, a laptop with two cards |
| Wi-Fi | Intel, Realtek, MediaTek, Broadcom |
| Computers | A laptop with a battery, a desktop without one |
| Firmware | UEFI with and without Secure Boot, BIOS |
