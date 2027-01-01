---
title: Getting started
nav_order: 2
---

# Getting started

## The window

![The main window, with the toolbar at the top, the tree on the left and a page on the right](images/main-window.png)

- **On the left** is the tree. Each entry is a **node**, and each node has a page. Click a node to see its page.
- **On the right** is the page of the selected node. Click it and type.
- **At the top** is the toolbar, with the commands in tabs.
- **At the bottom** is the status bar, with information about the page and the zoom.

## Make your first document

1. Start Morello.
2. Press **Add Node** in the **Tree** tab, or `Ctrl+N`. Type a name and press **Add Node**.
3. Click the page and write.
4. Press `Ctrl+S`. The first time, choose a name and a folder for the document.

A document is one file that ends in `.ctbx`. It holds all the nodes with their text, images, attached files and drawings. To copy your notes to another computer, copy that file.

If you have notes from CherryTree or CherryTree DocModel, read [Opening existing notes](existing-notes.md) first.

## The toolbar

| Tab | What it has |
|:--|:--|
| **File** | A button that opens a menu: open, save, import, export, print, preferences, tools and help |
| **Home** | Clipboard, text formats, lists, alignment and spelling |
| **Insert** | Images, tables, drawings, links and other objects |
| **Tree** | Adding, moving, sorting and protecting nodes |
| **View** | The parts of the window, zoom and full screen |
| **Table** | Appears when the cursor is in a [table](tables.md#size-alignment-borders-and-colours) |
| **Picture** | Appears when an [image](images-and-objects.md#images) is selected |

![The Home tab](images/home-tab.png)

These are always visible:

- beside **File**: back and forward between the nodes you visited, save, undo and redo;
- on the right: the search field. Type a word and press `Enter` to [search in all nodes](search.md).

A button with a small arrow has a menu with more commands of the same kind. The arrow of **Copy**, for example, has **Copy as Plain Text**.

In a narrow window the names of the buttons are hidden, and some groups become one button. Click it to see the buttons of the group.

Double-click a tab to hide the buttons and get more space for the page. Click a tab to show them again.

![The menu of the File button](images/file-menu.png)

You can [change the buttons and the menus](preferences.md#toolbar).

## Find a command

`Ctrl+Shift+P` opens the command palette. Type a part of the name of a command, choose it with the arrow keys and press `Enter`. The palette also shows the shortcut of each command.

![The command palette with the commands that have "table" in their name](images/command-palette.png)

## Show and hide parts of the window

| Part | Use |
|:--|:--|
| Tree | **View > Node Tree** (`Ctrl+[`) |
| [Timeline](undo-and-timeline.md#timeline) | **View > Timeline** (`Ctrl+]`) |
| Status bar | **View > Status Bar** |
| Everything except Morello | **View > Full Screen** (`F11`) |

![The View tab](images/view-tab.png)

`Ctrl+Tab` moves the cursor between the tree and the page.

## Zoom

Hold `Ctrl` and turn the mouse wheel, press `Ctrl++` and `Ctrl+-`, or use **-** and **+** at the right end of the status bar. Text, images and tables change size together, and the text below the pointer stays in its place. `Ctrl+0` goes back to the normal size.

A click on the number between **-** and **+** opens a list of sizes, from 50% to 200%. The arrow of the **100%** button in the **View** tab opens the same list.

With the pointer over the tree or the [timeline](undo-and-timeline.md#timeline), `Ctrl` and the wheel change the size of that part. After you click in one of them, `Ctrl++`, `Ctrl+-` and `Ctrl+0` work for it too. Both keep their size the next time you start Morello.

## Saving

`Ctrl+S` saves the document. Morello also saves it every 10 minutes when something has changed. A `*` before the name in the title of the window means that there are changes to save.

Before a document is saved, a copy of the file goes to its backups. They are hidden files next to the document, with names like `.notes.ctbx~`. Morello keeps the last three.

When you log out or shut down the computer, Morello saves your changes without asking. A document that has no file yet, or that Morello does not save by itself, goes into a new file with `_rescued_` in its name, in the folder that **File > Preferences > Open Preferences Directory** shows. Morello opens that file at the next start, and a message shows its path. If the document has a file of its own, the message shows that path too, because the original file does not have your last changes. The message comes at each start until you use **Save As** to give the new file a name and a place.

If there was more than one such document, only one opens. The message also names the new files of the others, one time. It names them even when no document opens at the start.

You can change how often the document is saved, how many backups to keep and their folder in **Preferences > General**.

**File > Save and Vacuum** also makes the file smaller, by removing the space that deleted content leaves in it.

## Help

`F1` opens this help. A click on the Morello icon beside **File** opens the **Help** menu, which is also at the end of the **File** menu.
