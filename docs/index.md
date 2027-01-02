---
title: Home
nav_order: 1
---

# Morello

Morello is a note-taking application. Your notes are pages in a tree, and a page can hold formatted text, images, tables, code and drawings. All of it is in one file.

It is built with Qt and based on [CherryTree DocModel](https://github.com/martinakos/cherrytree-docmodel), a fork of [CherryTree](https://github.com/giuspen/cherrytree) by Giuseppe Penone and Evgenii Gurianov. [About Morello](about.md) tells how one came from the other, what changed, and which documents they can share.

![The main window, with the tree on the left and a page with a table on the right](images/main-window.png)

## Install

{: .warning }
Morello is in beta: it is ready to try, and it can still have faults. Keep a copy of your documents somewhere else.

Get the file for your system from the [releases page](https://github.com/martinakos/morello/releases):

| System | File | How to install |
|:--|:--|:--|
| Ubuntu 24.04 or 26.04, Debian 12 or 13 | The `.deb` with the name of your system | `sudo apt install ./` followed by the name of the file |
| Other Linux systems | `.AppImage` | Allow it to run with `chmod +x`, then start it. It needs no installation |
| Windows 10 or 11, 64 bits | `_win64_setup.exe` | Run it |
| macOS 15 or later, on a Mac with an Apple processor | `.dmg` | Open it and drag **Morello** to the **Applications** folder |

**Windows** may show a warning, because the installer is not signed. Choose **More info**, then **Run anyway**.

**macOS** blocks the app the first time, because it is not signed with an Apple developer account. Close the message, open **System Settings > Privacy & Security**, and choose **Open Anyway**. To write formulas on a Mac, install [MacTeX](https://www.tug.org/mactex/) too.

Morello is tested automatically on Windows and macOS, and few people have used it there so far.

You can also build it from the source code: see [BUILDING.md](https://github.com/martinakos/morello/blob/main/BUILDING.md).

## Using it next to CherryTree

Morello is a separate program with its own settings. It can be installed on the same computer as CherryTree and CherryTree DocModel, and it leaves the programs that open your documents with a double-click as they are.

{: .warning }
If you already have CherryTree notes, read [Opening existing notes](existing-notes.md) before you edit them. Changes are saved to the file you opened, automatically, every 10 minutes.

## What you can do with it

| Feature | What it does |
|:--|:--|
| [Nodes and the tree](nodes.md) | Keep your notes in a tree, with icons, colours and tags |
| [Text, lists and code](text.md) | Headings, colours, to-do lists, coloured code and spelling |
| [Images, links and other objects](images-and-objects.md) | Images you can crop, links between notes, attached files, formulas and tables of contents |
| [Tables](tables.md) | Formatted text, images, links, lists and formulas inside table cells |
| [Drawing canvases](drawing-canvases.md) | Shapes, arrows, curves and text drawn over a page |
| [Search and replace](search.md) | Find text everywhere, and see each change before you replace |
| [Undo, redo and the timeline](undo-and-timeline.md) | Undo for text, objects, drawings and tree changes, and a history you can replay |
| [Text in images](text-in-images.md) | Search finds words inside screenshots and photos |
| [Password-protected areas](password-protection.md) | Encrypt one part of the tree |
| [AI agents](ai-agents.md) | An agent such as Claude Code can read and edit your notes, if you allow it |
| [Import, export and print](import-export.md) | PDF and HTML export that match the editor |
| [Preferences](preferences.md) | Light and dark theme, fonts, shortcuts, and a toolbar and menus you can change |

New to Morello? Start with [Getting started](getting-started.md).

## Report a problem

Open an issue on the [issues page](https://github.com/martinakos/morello/issues).
