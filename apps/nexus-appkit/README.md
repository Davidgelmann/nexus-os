# Nexus.AppKit

## Purpose

What every NEXUS application shares, on top of `Nexus.UI` and `Nexus.ShellKit`.

## Architecture

| Part | Content |
| --- | --- |
| `nexus::runApplication` | The main function: command line, one instance per user session, icon theme, start of the QML module |
| `LaunchRequest` | What a start asked for: page, files, command. A second start hands it to the running program |
| `AppWindow` | Window with wallpaper, glass scene, the user's appearance settings and Ctrl+Q |
| `SidebarWindow` | `AppWindow` with pages. The navigation moves to the top in a narrow window. `--page ID` opens a page |
| `EmptyState`, `MessageBanner`, `SettingRow` | Common content |
| `nexus_add_application` | CMake function that builds an application and its QML module |

Dialogs and menus come from `Nexus.UI`. They sit on the glass scene's overlay
and keep the Tab key inside. Bind `enabled` of a window's shortcuts to
`!modal`, or they work behind an open dialog.

## Dependencies

`Nexus.UI`, `Nexus.ShellKit` and KDBusAddons.

## Build and test

```sh
cmake --build --preset dev --target nexus-appkit
ctest --preset dev -R tst_appkit
```

## Known limitations

- Glass refracts the wallpaper of the window, not what lies behind the window.
- Texts are English only. All of them go through `qsTr()` or `tr()`.
