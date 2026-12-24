# Gaming

NEXUS OS plays games through Steam. Games made for Linux run directly. Many
games made for Windows run through Proton, which Steam installs by itself.

**No game has been tested on NEXUS OS with a real graphics card yet.** What this
page says about single games comes from their publishers, from Valve and from
players on other Linux systems.

## What to expect

| | |
| --- | --- |
| Works | Linux games on Steam, and most Windows games that are played alone or with friends |
| Often works | Online games whose publisher allows Proton in the anti-cheat software |
| Does not work | Online games whose anti-cheat refuses Linux. NEXUS OS cannot change that |
| Needs a little more | Games from other shops, such as Epic or GOG. They need a launcher from the Store, which NEXUS OS does not set up or check |

You need a graphics card with Vulkan 1.3. AMD and Intel need no extra driver.
NVIDIA needs one installation:

| NVIDIA cards | Driver |
| --- | --- |
| GTX 16, RTX 20 and newer | The recommended one, with "open" in its name |
| About GTX 750 to GTX 10 | 580. It is the last one for these cards |
| Older | None in the archive. Not suited to Windows games |

## Set up

This works on an installed system, not in the live session.

1. Install all updates in the Update Center and restart.
2. Open **Control Center > Gaming**. The page checks the computer and says what
   is missing.
3. NVIDIA only: if the page asks for the driver, install it on the **Hardware**
   page and restart. Then open the Gaming page again.
4. Choose **Install Steam and what is missing**. You see the list of packages
   first, and a password is asked. This adds Steam, 32-bit graphics drivers,
   access to controllers, GameMode and MangoHud. They come from Ubuntu's archive.
5. Choose **Open Steam**. At its first start Steam downloads itself from Valve,
   which can take several minutes. Then sign in or create an account.

Steam is proprietary software by Valve and not part of NEXUS OS. It and the games
run with your rights and can read your files. The Steam from Flathub in the Store
is an alternative with a sandbox. Volunteers make it, not Valve. Choose one of
the two: each has its own library, and the Launch options below do not
work in the sandbox.

## Windows games in Steam

Steam uses Proton for all Windows games since June 2025. If a game has no
**Install** button, look in Steam under **Settings > Compatibility**.

To use another version of Proton for one game:

1. Right-click the game, then **Properties > Compatibility**.
2. Turn on **Force the use of a specific Steam Play compatibility tool**.
3. Choose a version:

| Version | When |
| --- | --- |
| The newest with a number, such as Proton 11.0 | Normal choice |
| Proton Experimental | A new game does not run, or a report recommends it |
| An older number | The game worked before an update |

Players also recommend GE-Proton. It is not from Valve, and NEXUS OS does not
check it.

Before you buy, look the game up on [ProtonDB](https://www.protondb.com) and, if
it is played online, on [Are We Anti-Cheat Yet](https://areweanticheatyet.com).
Steam refunds most games within 14 days and with less than two hours played.

## Launch options

In Steam: right-click the game, **Properties > General > Launch options**.

@@LAUNCH@@

## Controllers

- Plug the controller in with a cable, or pair it in **Settings > Bluetooth**.
- The package `steam-devices` lets Steam use controllers directly. The Gaming
  page installs it. Unplug and reconnect the controller afterwards.
- Steam translates between controllers and games: **Settings > Controller**.
- If a game gets every press twice, change **Steam Input** in the game's
  **Properties > Controller**.

## Games on another disk

- **Do not use a Windows disk (NTFS) as a Steam library.** Valve advises against
  it. Windows games may not start, crash or lose data, because Proton needs file
  names and links that NTFS handles differently.
- Do not share one library between Windows and NEXUS OS. Install the game a second
  time on a Linux file system, such as Btrfs or ext4.
- Add a library in Steam under **Settings > Storage**.
- System snapshots do not cover your home folder, so also not your games. Keep
  saves in the Steam Cloud or in a backup.

## When a game does not work

Try these in order, and change one thing at a time.

1. **Control Center > Gaming**: solve what the page marks.
2. Restart. After an update of the graphics driver this is required, because the
   old driver is still running.
3. In Steam: **Properties > Installed files > Verify integrity of game files**.
4. Remove all launch options.
5. Try another version of Proton, see above.
6. Look the game up on ProtonDB. Reports often name the setting that helps.
7. Let Proton write a log. Set this launch option, start the game once, and look
   at `steam-NUMBER.log` in your home folder:

   ```text
   PROTON_LOG=1 %command%
   ```

   The log can hold names of folders and of your account. Read it before you
   publish it.

| What you see | Probable reason |
| --- | --- |
| Steam does not start, or a message about 32-bit libraries | The 32-bit graphics driver is missing or does not match. Install what the Gaming page lists, then restart |
| No Windows game starts | No Vulkan. The Gaming page names the reason |
| Very slow, and the page says "Drawn by the processor" | The graphics driver is missing |
| Slow on a laptop with two graphics chips | The game uses the slow one, see [Launch options](#launch-options) |
| Stutters at first, then better | The game is preparing its shaders. Wait for Steam's "Processing Vulkan shaders" |
| "Anti-cheat" error, or removed from a match | See below. Trying to get around it can cost you the account |
| Hangs with new Proton only | Try `PROTON_NO_NTSYNC=1 %command%`. If that helps, please report it |

To start Steam in a terminal and read its messages, close it and run `steam`.

## Anti-cheat

Easy Anti-Cheat and BattlEye can run under Proton, but each publisher has to
allow it for its game. Many do not. Vanguard (Riot), Javelin (EA) and Ricochet
(Activision) do not run on Linux.

- An update of a game can block Linux at any time. Apex Legends did in 2024.
- Do not try to get around a block. Bungie bans players of Destiny 2 for it.
- If you need such a game, keep Windows beside NEXUS OS, see
  [INSTALLATION.md](INSTALLATION.md#beside-windows).

Of the 1,167 games on Are We Anti-Cheat Yet, 196 are marked as supported and 281
as running without a promise. 688 are broken or refused, and 2 are planned
(24 December 2026). The list only holds games with anti-cheat software.

## Compatibility list

Read on 24 December 2026. This is a selection of well-known games, not a promise.

- **ProtonDB** is the grade from players' reports, on any Linux and any hardware:
  platinum runs as it is, gold after small changes, silver with problems. The number of
  reports is in brackets. The copies that we read were up to three weeks old, those
  of Steam's store and Valve's tests up to three months.
- **Anti-cheat** is the state in the data of Are We Anti-Cheat Yet. "Running"
  means that it works without a promise from the publisher.
- **Tested on NEXUS OS** changes only after a filled-in [test sheet](#nexus-test-sheet).

### Made for Linux

| Game | Status | Source | Tested on NEXUS OS |
| --- | --- | --- | --- |
| Counter-Strike 2 | Linux version. Valve's servers work. FACEIT refuses Linux | [Steam][s730], [AWACY] | not yet |
| Dota 2 | Linux version, anti-cheat supported | [Steam][s570], [AWACY] | not yet |
| Team Fortress 2 | Linux version, anti-cheat supported | [Steam][s440], [AWACY] | not yet |
| War Thunder | Linux version, anti-cheat supported | [Steam][s236390], [AWACY] | not yet |
| Valheim | Linux version | [Steam][s892970] | not yet |
| Factorio | Linux version | [Steam][s427520] | not yet |
| Stardew Valley | Linux version | [Steam][s413150] | not yet |

### Runs with Proton

| Game | ProtonDB | Anti-cheat | Source | Tested on NEXUS OS |
| --- | --- | --- | --- | --- |
| Cyberpunk 2077 | Gold (2,833). Valve: Steam Deck Verified | Not in the data | [ProtonDB][p1091500], [Valve][v1091500] | not yet |
| The Witcher 3 | Platinum (1,909) | Not in the data | [ProtonDB][p292030] | not yet |
| Baldur's Gate 3 | Gold (1,541) | Not in the data | [ProtonDB][p1086940] | not yet |
| Red Dead Redemption 2 | Gold (1,488) | Story only. Online play was not looked up | [ProtonDB][p1174180] | not yet |
| Elden Ring | Gold (2,115) | Supported | [ProtonDB][p1245620], [AWACY] | not yet |
| Dead by Daylight | Gold (1,057) | Supported on Steam. The Epic version is broken | [ProtonDB][p381210], [AWACY] | not yet |
| Overwatch 2 | Platinum (1,274) | Supported | [ProtonDB][p2357570], [AWACY] | not yet |
| Rocket League | Platinum (883) | Supported since April 2026 | [ProtonDB][p252950], [AWACY] | not yet |
| THE FINALS | Gold (1,722) | Supported | [ProtonDB][p2073850], [AWACY] | not yet |
| ARC Raiders | Platinum (1,089) | Running | [ProtonDB][p1808500], [AWACY] | not yet |
| Helldivers 2 | Gold (2,204) | Running | [ProtonDB][p553850], [AWACY] | not yet |
| Marvel Rivals | Gold (1,666) | Running | [ProtonDB][p2767030], [AWACY] | not yet |

### Needs care

| Game | Status | Source | Tested on NEXUS OS |
| --- | --- | --- | --- |
| Grand Theft Auto V | The story works, with BattlEye turned off for it in the launcher. ProtonDB: gold (2,289). **GTA Online is refused** | [Rockstar][rockstar], [ProtonDB][p271590], [AWACY] | not yet |
| Halo Infinite | ProtonDB: silver (802), newer reports gold. Valve: Playable on the Steam Deck. Anti-cheat supported | [ProtonDB][p1240440], [Valve][v1240440], [AWACY] | not yet |
| Fortnite | Beta on Linux since 2 December 2026, through Proton and the Epic Games Launcher, without tournaments. Epic names Ubuntu among the tested systems | [Epic][epic], [AWACY], [requirements][eac] | not yet |

**Fortnite on NEXUS OS is open.** Epic requires Secure Boot with a key that it
knows. Reports about the requirements add TPM 2.0, measured boot, signed kernel
modules, kernel lockdown and an active IOMMU. Are We Anti-Cheat Yet also notes
Linux 7.3 or newer. NEXUS OS has 7.0, so it probably does not work, even though
kernel and boot loader are Ubuntu's own. Epic's own technical page could not be
read for this list.

### Blocked by anti-cheat

| Game | Status | Source | Tested on NEXUS OS |
| --- | --- | --- | --- |
| Apex Legends | Refused by the publisher since 31 October 2024 | [EA][apex], [AWACY] | not yet |
| Battlefield 6 | Refused, Javelin does not run on Linux. EA has advertised work on SteamOS support, without a date | [Windows Central][bf6], [Notebookcheck][ea], [AWACY] | not yet |
| Call of Duty: Black Ops 7 | Refused, Ricochet wants TPM 2.0 and Secure Boot under Windows | [PCGamesN][bo7], [AWACY] | not yet |
| Destiny 2 | Refused. Getting around it leads to a ban | [Bungie][destiny], [AWACY] | not yet |
| League of Legends | Refused, Vanguard | [Riot, reported by GamingOnLinux][riot], [AWACY] | not yet |
| Rainbow Six Siege | Refused | [AWACY] | not yet |
| Rust | "There are no plans to support Proton or Linux", November 2025 | [GamesRadar][rust], [AWACY] | not yet |
| Valorant | Refused, Vanguard | [AWACY] | not yet |

[AWACY]: https://github.com/AreWeAntiCheatYet/AreWeAntiCheatYet/blob/HEAD/games.json
[s730]: https://store.steampowered.com/app/730/
[s570]: https://store.steampowered.com/app/570/
[s440]: https://store.steampowered.com/app/440/
[s236390]: https://store.steampowered.com/app/236390/
[s892970]: https://store.steampowered.com/app/892970/
[s427520]: https://store.steampowered.com/app/427520/
[s413150]: https://store.steampowered.com/app/413150/
[p252950]: https://www.protondb.com/app/252950
[p271590]: https://www.protondb.com/app/271590
[p292030]: https://www.protondb.com/app/292030
[p381210]: https://www.protondb.com/app/381210
[p553850]: https://www.protondb.com/app/553850
[p1086940]: https://www.protondb.com/app/1086940
[p1091500]: https://www.protondb.com/app/1091500
[p1174180]: https://www.protondb.com/app/1174180
[p1240440]: https://www.protondb.com/app/1240440
[p1245620]: https://www.protondb.com/app/1245620
[p1808500]: https://www.protondb.com/app/1808500
[p2073850]: https://www.protondb.com/app/2073850
[p2357570]: https://www.protondb.com/app/2357570
[p2767030]: https://www.protondb.com/app/2767030
[v1091500]: https://store.steampowered.com/saleaction/ajaxgetdeckappcompatibilityreport?nAppID=1091500
[v1240440]: https://store.steampowered.com/saleaction/ajaxgetdeckappcompatibilityreport?nAppID=1240440
[rockstar]: https://support.rockstargames.com/articles/1nenwhZlVrJY6CTFeSS2Fx/grand-theft-auto-online-battleye-faq
[epic]: https://onlineservices.epicgames.com/news/eac-linux-v2-brings-fortnite-to-linux-in-beta
[eac]: https://hwbusters.com/news/fortnite-on-linux-is-coming-and-easy-anti-cheat-v2-wants-secure-boot-a-tpm-and-not-your-steam-deck/
[apex]: https://forums.ea.com/blog/apex-legends-game-info-hub-en/dev-team-update-linux--anti-cheat/9468053
[bf6]: https://www.windowscentral.com/gaming/can-i-play-battlefield-6-on-steam-deck-rog-xbox-ally-and-other-gaming-handheld-pcs
[ea]: https://notebookcheck.net/First-Epic-Games-now-EA-Linux-gaming-could-be-at-a-turning-point.1471712.0.html
[bo7]: https://www.pcgamesn.com/call-of-duty-black-ops-7/steam-deck
[destiny]: https://help.bungie.net/hc/en-us/articles/360049024592-Destiny-2-Steam-Guide
[riot]: https://www.gamingonlinux.com/2024/04/riot-games-talk-vanguard-anti-cheat-for-league-of-legends-and-why-its-a-no-for-linux/comment_id=261149
[rust]: https://www.gamesradar.com/games/survival/rust-dev-shoots-down-hopes-of-playing-the-hit-survival-game-on-valves-steam-machine-there-are-no-plans-to-support-proton-or-linux

@@SHEET@@
