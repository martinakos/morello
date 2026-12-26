# Morello Project Guide for Claude

## Project Overview

Morello is a hierarchical note-taking application: C++17, Qt 6 Widgets (6.4 or later). It is based on cherrytree-docmodel, whose release 24 (GTK 3) is the reference for behaviour. Its source is in `../cherrytree` and is never changed.

All source lives in `src/ct/`, named `ct_<feature>.[h|cc]`. The files keep the names and the classes of cherrytree-docmodel, so `git log --follow` shows their history.

## Targets

| Target | Contents |
|---|---|
| `morello_core` | QtCore and QtNetwork only, no user interface: model, commands, delta engine, encryption, file system |
| `morello_shared` | Qt Widgets: text engine, text view, widgets, main window, dialogs, storage, exports |
| `morello` | The program |

## Architecture

- **Model**: `ct_document_model` / `ct_node_content` (document in memory, no user interface); `ct_treestore` (tree of pages and its Qt model); `ct_storage_sqlite` (documents), `ct_storage_xml` (XML of the content of a page)
- **Text engine**: `ct_text_buffer` (`CtTextBuffer`, `CtTextIter`, `CtTextTag` over a `QTextDocument`), `ct_object_host` (widgets inside text)
- **View**: `ct_main_win`, `ct_text_view`
- **Controller**: `ct_actions_*.cc`, one file per concern
- **Bridge**: `ct_command_bridge` connects the signals of the buffer to the document model and the commands

`ARCHITECTURE_CHANGES.md` explains the document model and the commands.

## Helper classes

| Class | File | Use |
|---|---|---|
| `CtString` | `ct_string.h` | `QString` with `std::string` style methods. Converts from and to UTF-8 `std::string` |
| `CtFileOffset`, `CtOffset` | `ct_string.h` | Offsets as they are in files |
| `CtSignal`, `CtConnection` | `ct_signal.h` | Signals without `QObject` |
| `CtXmlDocument`, `CtXmlElement` | `ct_xml.h` | XML |
| `ctlog::info("{}", x)`, `ct_format` | `ct_logging.h` | Log and text formatting |

## Rules

- **`CtNodeContent` is the source of truth**, not the text buffer. The buffer is a view that is built again by undo and redo.
- **The two directions of synchronisation exclude each other**: while editing, signals of the buffer update the model; in undo and redo, commands update the model and `BridgeObserver` updates the buffer. The `BridgeOp` enum enforces this.
- **Offsets in memory are `QString` positions, where an emoji counts as two. Offsets in files are characters.** Convert with `CtOffset` where data enters or leaves the program: node XML, SQLite, timeline, AI agent server.
- **`morello_core` has no user interface.** It links only to QtCore and QtNetwork.
- **New undoable operations need a `CtCommand` subclass.** Group related steps in a `CompoundCommand`.
- `QTextDocument`'s own undo is off. `CtCommandManager` does all undo.
- A `QTextDocument` sends no change signals until it has a layout: `CtTextBuffer` creates one.
- `QT_NO_KEYWORDS` is set: write `Q_EMIT`, `Q_SIGNALS` and `Q_SLOTS`.
- Use nothing newer than Qt 6.4.

## Building and testing

```sh
cmake -S . -B build -G Ninja
ninja -C build
QT_QPA_PLATFORM=offscreen ctest --test-dir build
```

Tests never open a window on the desktop: run them with `QT_QPA_PLATFORM=offscreen`.

## Naming Conventions

- Files: `ct_<feature>.[h|cc]`
- Classes: PascalCase with `Ct` prefix (`CtMainWin`, `CtNodeContent`)
- Private members: camelCase with `_` prefix (`_pCtMainWin`, `_nodeId`)
