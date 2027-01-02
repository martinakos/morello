---
title: Opening existing notes
nav_order: 15
---

# Opening existing notes

Morello opens the SQLite documents of CherryTree DocModel (`.ctbx`) and of the original CherryTree (`.ctb`). It saves `.ctbx` documents, which CherryTree DocModel can open too. [About Morello](about.md#are-the-documents-compatible) has more about this.

{: .warning }
Saving writes to the file you opened, even when it belongs to another program. Autosave is on by default and saves changes every 10 minutes. Use **Save As** before you change anything in a document that you still use in another program.

## Make a copy first

1. Open your document with **File > Open File** (`Ctrl+O`).
2. Choose **File > Save As** (`Ctrl+Shift+S`) before you edit anything.
3. Choose a name and a folder, and save.

From then on you work in the new file, and the original file stays as it was.

A `.ctb` document needs this even more: the original CherryTree does not support rich tables, drawing canvases or password-protected areas, and they can be lost when it saves a document that has them. Morello tells you when you open one:

![The warning when you open a .ctb document](images/ctb-warning.png)

A later version of Morello can add things that the earlier versions do not know. A document that has them opens only in a version that knows them. Earlier versions say that the document needs a newer Morello, and leave the file as it is.

Morello also copies the document into its [backups](getting-started.md#saving) before it saves it for the first time.

## What changes in an old document

Every page in Morello has formatted text, and every table is a rich table. Some things of the older programs become one of these when you open the document:

| In CherryTree | In Morello |
|:--|:--|
| Code box | A table with one cell, in a monospace font and with the colours of its language |
| Page of source code | A page with its code in a table with one cell |
| Page of plain text | A page of formatted text, without any formatting yet |
| Simple table | A rich table |
| Shared node, which shows the page of another node | A page of its own, with a copy of the content |
| Bookmark | Not shown, but kept in the file. [Tags](nodes.md#tags) can do the same |

The file itself keeps the old form until you save it.

## Documents in other formats

CherryTree can also save as XML (`.ctd`, `.ctdx`), as an encrypted file (`.ctz`, `.ctx`, `.ctzx`, `.ctxx`) and as a folder with files. Morello does not open these. To convert one:

1. Open it in CherryTree DocModel.
2. Choose **File > Save As** and the storage type **SQLite, Not Protected (.ctbx)**.
3. Open the new file in Morello.

An encrypted document is not encrypted after this. To encrypt the notes that need it, use [password-protected areas](password-protection.md), and then delete the backups that you no longer need.
