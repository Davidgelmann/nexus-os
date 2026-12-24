# NEXUS Files

## Purpose

Browse, copy, move, rename, restore and delete files on this computer, on
connected drives and in the trash.

```sh
nexus-files            # the home folder
nexus-files FOLDER     # a folder, also as file: or trash: address
nexus-files FILE       # the folder of a file, with the file selected
```

## Architecture

| Part | Content |
| --- | --- |
| `src/filenames` | Rules for names and addresses: what is valid, free, the same file or inside a folder |
| `src/fileoperations` | Copy, move, trash, delete, restore, rename, new folder and undo |
| `src/filetask` | One operation: its KIO jobs one after the other, progress, question and cancelling |
| `src/jobprompter` | Turns questions of KIO into questions for the user and decides which answers are safe |
| `src/kioerrors` | Errors of KIO in plain words |
| `src/foldersource`, `src/foldermodel` | The files of a folder, sorted, filtered and selected |
| `src/thumbnailer`, `src/thumbnail` | Small pictures of files and the item that shows them |
| `src/navigation` | History, path and typed addresses |
| `src/placesmodel` | Folders of the user, the trash and drives (Solid) |
| `src/fileclipboard` | Cut and copy, shared with KDE and GNOME programs |
| `src/fileproperties`, `src/openwith`, `src/viewsettings` | Properties, applications for a file, saved view |
| `qml/` | Window, both views, path, places, task bar and dialogs |

KIO does all the work on files, outside the thread of the window.

### No file is lost

- Nothing is replaced without a question. The question starts on "Keep both",
  or on the first safe answer if that is not possible.
- A file never replaces a folder and a folder never replaces a file. Folders
  are merged, with a new question for each file that exists in both.
- A file cannot be replaced by itself through another name, nor by a second
  file of the same operation.
- A folder cannot be copied or moved into itself, also not through a link.
- Links are copied, moved and deleted as links. Their targets stay untouched.
- Delete moves to the trash. Shift+Delete and emptying the trash ask first, and
  the question starts on "Cancel". If a drive has no trash, the program says so
  and deletes nothing.
- Undo never overwrites. It is not offered after a file was replaced or
  folders were merged. Undo of a copy moves the copies to the trash.
- Cancelling a move leaves every file complete in at least one place. Closing
  the window during an operation asks first.
- Opening a file never runs it, also not scripts and `.desktop` files.
- Names are shown without line breaks, control characters and marks that turn
  the direction of text.

## Dependencies

`Nexus.UI`, `Nexus.ShellKit`, `Nexus.AppKit`, KDE Frameworks 6 (KIO, Service,
Solid, CoreAddons). Thumbnails need the thumbnailers of `kio-extras`.

## Build and test

```sh
cmake --build --preset dev --target nexus-files
ctest --preset dev -R 'tst_file'
```

`tst_filenames` covers names and addresses, `tst_fileoperations` what happens to
real files in a temporary folder, `tst_filemodels` the models, `tst_fileswindow`
and `tst_filesactions` the window, and `tst_filespictures` saves pictures of it.

## Known limitations

- Only local files and the trash, no network folders.
- No dragging of files, no tabs, and search only looks at names in the open
  folder.
- Undo keeps the last 20 operations of the window and is gone when it closes.
- Permissions are shown but cannot be changed.
- Text and pictures from the clipboard cannot be pasted as a file.
