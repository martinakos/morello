---
title: About Morello
nav_order: 17
---

# About Morello

Morello is the third step of a line of programs. Each one builds on the one before.

| Program | What it is |
|:--|:--|
| [CherryTree](https://github.com/giuspen/cherrytree) | The original, by Giuseppe Penone and Evgenii Gurianov |
| [CherryTree DocModel](https://github.com/martinakos/cherrytree-docmodel) | A fork of CherryTree with a new way to keep the document in memory, and features built on it |
| Morello | The notes and features of DocModel in a new program with a new interface |

The morello is a dark, sour cherry.

## From CherryTree to CherryTree DocModel

CherryTree has been developed since 2009. It keeps notes in a tree, works on Linux, Windows and macOS, and is free software.

Martin Tosas ([martinakos](https://github.com/martinakos)), the author of DocModel and Morello, has used CherryTree since 2018, after moving from Windows to Linux and no longer being able to use OneNote. CherryTree was the replacement Martin chose, but it had no way to organise charts and screenshots inside tables.

Formatted text and images inside table cells did not fit well with the way undo worked in CherryTree. So the inside of the program changed first:

- the document is kept in its own **model**, and the editor shows a view of it;
- each edit is a small **command** that can be undone and done again.

This gave the fork its name, DocModel, and made these features possible:

- formatted text, images, links and formulas inside table cells;
- undo and redo for everything, with a list of steps;
- drawing canvases;
- a timeline of edits that can be replayed;
- search in the text of images;
- password-protected areas;
- access for AI agents.

## From CherryTree DocModel to Morello

Morello has the same document model and the same features. The user interface is new. It is written with Qt, while CherryTree and DocModel use GTK.

### A more focused program

CherryTree does many things for many kinds of users, and that is one of its strengths. Morello concentrates on formatted notes, and offers one way to do each thing:

| | CherryTree and DocModel | Morello |
|:--|:--|:--|
| **Storage** | SQLite, XML or a folder of files | One SQLite file |
| **Encryption** | The whole document. DocModel also has protected areas | Protected areas |
| **Nodes** | Formatted text, plain text or source code | Every node has formatted text |
| **Tables** | Rich, plain and light tables in DocModel | Every table is a rich table |
| **Code** | Code boxes and code nodes | Coloured code in the text or in a table |
| **Running code** | A terminal, and commands for each language | |
| **Favourite nodes** | Bookmarks | Tags, and a field to find a node |
| **Import** | Many note programs | Markdown, HTML, plain text and CherryTree documents |

If you need something from the middle column, CherryTree and CherryTree DocModel are still a good choice.

### What is new or better

**Interface**

- A toolbar with tabs instead of menus and rows of buttons. The **Table** and **Picture** tabs appear when you need them.
- A light and a dark theme for the whole program. The dark theme does not change the colours of the document.
- The toolbar and all the menus can be changed while you see the result.
- Images are cropped on the page, and tables are changed from their tab, without extra windows.
- A field above the tree to find a node by its name.

**Search**

- Search is much faster. Morello reads each node once and takes all its matches in one pass. In CherryTree and DocModel the search starts again after each match.
- The matches are grouped by node, with the text found in colour.
- Replace shows how each line will be, lets you choose the matches, and is one step of undo.

**Editing**

- Undo changes only the part of the page that is different, so it is faster in long pages.
- A table of contents finds the headings by itself, without anchors.
- Text can be aligned with or without wrapping.
- Text in images is also found when the image is inside a table.

## Are the documents compatible?

**With CherryTree DocModel, yes, in both directions.** Both programs use the same `.ctbx` file, with the same content: text, tables, images, formulas, attached files, drawings and protected areas. When you open a page of code or a code box in Morello, it [becomes a table](existing-notes.md#what-changes-in-an-old-document), and it stays a table after you save.

**With the original CherryTree, in one direction.** Morello opens the SQLite documents of CherryTree, `.ctb`. Save them with **Save As** as a `.ctbx` document before you edit them. CherryTree does not support rich tables, drawings and protected areas, and they can be lost if it saves a document that has them.

[Opening existing notes](existing-notes.md) explains how to do it, and how to convert the other formats.

## Licence and thanks

Morello is free software under the [GNU General Public License](https://github.com/martinakos/morello/blob/main/license.txt), version 3 or later, like CherryTree.

Many thanks to Giuseppe Penone, Evgenii Gurianov, the translators and everyone else who has contributed to CherryTree. Morello would not exist without their work.

Morello also uses [Qt](https://www.qt.io), [KSyntaxHighlighting](https://invent.kde.org/frameworks/syntax-highlighting) for the colours of code, [Hunspell](https://hunspell.github.io) for the spelling, [PaddleOCR](https://github.com/PaddlePaddle/PaddleOCR) and [ncnn](https://github.com/Tencent/ncnn) for the text in images, and the [Lucide](https://lucide.dev) icons.

Morello has been developed using [Claude Code](https://claude.com/claude-code), the AI coding agent of Anthropic.
