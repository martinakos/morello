---
title: Home
nav_order: 1
---

# Morello

Morello is a note-taking application. Your notes are pages in a tree, and a page can hold formatted text, images, tables, code and drawings. All of it is in one file.

It is built with Qt and based on [CherryTree DocModel](https://github.com/martinakos/cherrytree-docmodel), a fork of [CherryTree](https://github.com/giuspen/cherrytree) by Giuseppe Penone and Evgenii Gurianov. [About Morello](about.md) tells how one came from the other, what changed, and which documents they can share.

![The main window, with the tree on the left and a page with a table on the right](images/main-window.png)

## Install

{: .note }
There is no release of Morello yet. For now you can build it from the source code.

On Ubuntu 24.04 or later, or Debian 12 or later, get the code and follow [BUILDING.md](https://github.com/martinakos/morello/blob/main/BUILDING.md), which has the packages to install and the commands:

```sh
git clone https://github.com/martinakos/morello.git
```

The first release will be on the [releases page](https://github.com/martinakos/morello/releases).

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
