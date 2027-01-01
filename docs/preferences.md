---
title: Preferences
nav_order: 14
---

# Preferences

Open the preferences with `Alt+Shift+P`, or with **File > Preferences > Preferences**. You can go on working in the main window while they are open, and most changes show at once.

In this help, **Preferences > Text** means the Text page of that window.

## General

![The General page in Preferences](images/pref-general.png)

| Setting | What it does |
|:--|:--|
| Theme | See [Light and dark theme](#light-and-dark-theme) |
| Page Border | Shows the page as a sheet with a border and a shadow. Without it, the page fills all its part of the window |
| Saving | How often the document is [saved](getting-started.md#saving), how many backups to keep and where |
| Password Protection | When [protected areas](password-protection.md) lock by themselves |
| Reload Document From Last Session | Opens the last document when Morello starts |
| Ask Before AI Agents Delete | See [AI agents](ai-agents.md#stay-in-control) |
| Enable Debug Log | Writes a file with details of what the program does, to report a problem. It has names of files, and no text of your notes. It starts the next time you start Morello |
| Language | The language of the program. It changes the next time you start it |

### Light and dark theme

The theme is for the whole program.

![The main window in the dark theme](images/dark-theme.png)

The dark theme changes only how a page looks on your screen: a yellow highlight becomes a dark yellow, and black text becomes light. The document keeps its colours, so it looks the same as always in the light theme, in an export and on paper.

To change single colours of a theme:

1. Choose **File > Preferences > Open Preferences Directory**, and then close Morello.
2. Open `config.cfg` in a text editor. The colours are under `[theme_light]` and `[theme_dark]`.
3. Remove the `#` at the start of a line and write another colour, such as `accent=#8fb8ff`.
4. Save the file and start Morello.

To go back to the original colour, delete the line.

## Text

![The Text page in Preferences](images/pref-text.png)

Here you choose the language of the [spelling](text.md#spelling), the list of symbols, the [replacements while you type](text.md#symbols-while-you-type), the format of the timestamp, the largest size of an [attached file](images-and-objects.md#attached-files), and how text is wrapped and selected.

## Format

![The Format page in Preferences](images/pref-format.png)

Here you change how big each heading is and whether it has a colour, the colours of monospace text, and the fonts of the text, of monospace text and of the tree.

## Node Tree

![The Node Tree page in Preferences](images/pref-tree.png)

A node without an icon of its own has a cherry, with a colour for each level of the tree. You can choose one icon for all of them, or no icon. The page also has a setting to draw lines between the nodes and their subnodes.

## Timeline

See [the settings of the timeline](undo-and-timeline.md#settings).

## Toolbar

![The Toolbar page in Preferences, with the menu of the File button](images/pref-toolbar.png)

Choose at the top what to change: **File** is the menu of the **File** button, and the others are the tabs. Then:

- press **+** to add a command, a separator or a submenu after the selected line;
- press **-** to remove the selected line;
- drag a line to move it, also into a submenu;
- press the button at the bottom right to go back to the default list.

In a tab, a separator starts a new group of buttons, and a submenu is a button with an arrow that opens a menu, such as **Move** and **Sort**. A new submenu shows its button when it has a command.

A button that does something can have a menu too, such as **Duplicate**. To give a menu to another button, select it, press **+** and choose **Menu for the Button**. Then add the commands to it.

The **Table** and **Image** tabs always have the same buttons.

## Context Menus

This page works the same way for the menus that open with a right-click. There is one for each kind of thing: node, text, link, image, table cell and others.

![The Context Menus page in Preferences](images/pref-menus.png)

### Move nodes to a favourite place

You can add an item that moves the selected node to a place you use often, such as an "Archive" node:

1. In **Context Menus**, choose **Node** and press **+**.
2. Choose **Move to Parent**.
3. Select the node to move things to.

In a tab of the toolbar it becomes a button.

## Keyboard Shortcuts

Select a command and press the button with the pencil to choose its keys. The button at the bottom right goes back to the default keys. The defaults are in [Keyboard shortcuts](shortcuts.md).

![The Keyboard Shortcuts page in Preferences](images/pref-shortcuts.png)

## Use the same preferences on another computer

**File > Preferences > Export Preferences** saves them in a file, and **Import Preferences** reads that file.
