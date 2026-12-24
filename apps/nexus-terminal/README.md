# NEXUS Terminal

## Purpose

A terminal with tabs for the shell and other text programs.

```sh
nexus-terminal                    # the shell in the home folder
nexus-terminal FOLDER             # the shell in a folder
nexus-terminal -- COMMAND ARGS    # a command, also with -e instead of --
```

The window closes when the last program ends without an error. After a failure
the tab stays, says why and offers to start again.

## Architecture

| Part | Content |
| --- | --- |
| `src/ptyprocess` | Starts a program in a pseudo terminal, reads, writes, resizes and collects its exit status |
| `src/terminalscreen` | libvterm: turns output into lines of cells and keys into bytes. Keeps the scrollback |
| `src/terminalsession` | One tab: a `PtyProcess` and its `TerminalScreen` |
| `src/terminaltext` | Finds words, lines, links and matches on the screen |
| `src/pastefilter` | Cleans pasted text and window titles |
| `src/colorpalette` | The 256 colours for light and dark, with enough contrast |
| `src/terminalpainter` | Draws cells on a fixed grid |
| `src/terminalview` | The QML item: keyboard, input method, mouse, selection, scrolling and cursor |
| `src/terminalsettings` | Preferences in `nexus-os/NexusTerminal.conf` |
| `src/startplan` | Folder or command from the command line |
| `qml/` | Window, tab bar, page of a tab, search and preferences |

Only `TerminalView` and the QML files need a window. A test can use the rest
without one.

### Output is not trusted

- Programs cannot read or write the clipboard. OSC 52 is ignored.
- Answers to questions from a program never contain a Return or another control
  character except Escape. The window title cannot be asked for.
- Titles lose control characters and invisible ones, and are cut at 200
  characters.
- Only `http` and `https` addresses are links, and only Ctrl and a click open
  them.
- Pasted text loses all control characters except Tab and Return, so it cannot
  end a bracketed paste. Several lines need a confirmation unless the program
  asked for bracketed paste.
- Output is read for 8 ms at a time. The kernel makes a fast program wait, so
  the memory does not fill and the window stays usable.
- The scrollback of a tab takes at most 256 MB. After that the oldest lines go,
  even if fewer lines than the preference are left.
- Programs inherit no open files except their terminal.

## Dependencies

`Nexus.UI`, `Nexus.ShellKit`, `Nexus.AppKit` and libvterm 0.3. Linux 5.11 or
newer, for `close_range`.

## Build and test

```sh
cmake --build --preset dev --target nexus-terminal
ctest --preset dev -R tst_terminal
```

`tst_terminalscreen` covers escape sequences, keys and filters,
`tst_terminalsession` real programs, `tst_terminalwindow` the window and
`tst_terminalpictures` saves pictures of it. Under AddressSanitizer the check of
memory use in `tst_terminalsession` fails, because the sanitizer keeps freed
memory.

## Known limitations

- Lines are not wrapped again when the window gets another width. What is right
  of a narrower window is lost.
- No pictures (Sixel), no links with hidden addresses (OSC 8) and no ligatures.
  Text that runs from right to left is shown in the order of its cells.
- F13 and higher keys are not sent.
- A cell takes 16 bytes. 100,000 full lines of 120 columns are about 190 MB for
  each tab. Many tabs together have no common limit.
- Closing asks about the program in the foreground, not about jobs in the
  background.
