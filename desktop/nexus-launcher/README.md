# NEXUS Launcher

The launcher starts applications and searches. It opens as a card in the middle
of the active screen when the user presses the Meta key or Meta+Space, or when
another component calls it over D-Bus.

## Use

| Input | Effect |
| --- | --- |
| Any letter | Searches, wherever the focus is |
| Arrow keys | Move in the grid or the results |
| Tab | Moves between search, categories, applications and buttons |
| Return | Opens the selected entry |
| Menu key, right click | Opens the menu: open, actions of the program, keep in dock |
| Escape | Clears the search first and closes the launcher second |

Results are applications, plain calculations, pages of the system settings and,
always last, a web search. Return copies the result of a calculation. The web
search is never selected on its own, so a mistyped name is not sent anywhere.

## Architecture

| Part | Task |
| --- | --- |
| `AppCatalog` | Reads applications and settings pages from KDE's database |
| `AppListModel` | Gives the grid one category, all applications or the most used |
| `SearchModel`, `searchquery` | Rank the results: name, word, acronym, part, keyword, typo |
| `calculator` | Parses arithmetic. It never runs text as code |
| `UsageStore` | Counts starts in `$XDG_STATE_HOME/nexus-os/launcher-usage.json` |
| `LauncherShortcut` | Registers the global shortcut with KGlobalAccel |
| `UserInfo`, `RoundPicture` | Show who is logged in |
| `qml/` | The interface. `Main.qml` is the window, `LauncherCard.qml` the card |

The usage file stays on the computer, only its owner can read it, and the
"Clear" button above the most used applications deletes it. The status on D-Bus
is `open`, true or false.

## Dependencies

Qt 6.10, LayerShellQt, KDE Frameworks (CoreAddons, GlobalAccel, KIO, Service)
and `Nexus.ShellKit`. AccountsService and the system settings are optional.

## Build and test

```sh
tools/container.sh cmake --preset dev
tools/container.sh ninja -C build/dev
tools/container.sh ctest --test-dir build/dev -R 'tst_(calculator|search|usagestore|launcherwindow)'
tools/container.sh tests/integration/session.sh tests/integration/launcher.sh
```

The last command needs all shell components built. It also takes `Dark` as an
argument.

## Known limitations

- KDE's database lists applications only if a menu file is installed. Plasma
  brings one. A session without it shows no applications.
- Files are not searched, because Baloo would be a new dependency.
- The web search always uses DuckDuckGo.
- The settings pages are not covered by the session test, because the
  development container has no system settings.
- The layout is not mirrored for languages that are written from right to left.
