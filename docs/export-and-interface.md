---
title: Import, export, menus and toolbars
nav_order: 10
---

# Import, export, menus and toolbars

## Import

**File > Import** adds nodes to the open document from:

- another Morello or CherryTree SQLite document;
- a plain text, HTML or Markdown file;
- a folder with such files. The folders become nodes.

You can undo an import like any other change.

## Export to PDF and HTML

Choose **File > Export**, then the format. You can export the selected text, the selected node, the node and its subnodes, or the whole tree.

PDF and HTML look like the page in the editor. They keep tables, drawing canvases, paragraph alignment and links between nodes.

- **PDF** is always made at 100% size, whatever the zoom. A table that is too wide for the page is made smaller, and the text around it keeps its size.
- **HTML** uses the page colours of the light theme. The page with the tree shows the node icons.

You can also export to plain text, or to another Morello document.

{: .note }
The content of locked [password-protected areas](password-protection.md) is left out. Unlock them first if you need it.

### Print

**File > Print** (`Ctrl+P`) prints the same pages as the PDF export. Choose the paper and the margins in **File > Page Setup**.

### Export from the command line

```sh
morello notes.ctbx --export_to_pdf_dir ~/export
morello notes.ctbx --export_to_html_dir ~/export
morello notes.ctbx --export_to_txt_dir ~/export
```

Add `--export_overwrite` to replace files that already exist. The exit code is 1 when something could not be exported. For all the options, run `morello --help`.

## Change the toolbar and the menus

Open the preferences (`Shift+Alt+P`) and go to the **Toolbar** page. Choose at the top what to change: **File** is the menu of the **File** button, and the others are the tabs. Then:

- press **+** to add a command, a separator or a submenu after the selected line;
- press **-** to remove the selected line;
- drag a line to move it, also into a submenu;
- press the button at the bottom right to go back to the default list.

You can go on working in the main window while the preferences are open, and see each change there.

![The Toolbar page in Preferences, with the buttons of the Tree tab](images/toolbar-preferences.png)

In a tab, a separator starts a new group of buttons, and a submenu is a button with an arrow that opens a menu, such as **Move** and **Sort**. A new submenu shows its button when it has a command.

A button that does something can have a menu too, such as **Duplicate**. To give a menu to another button, select it, press **+** and choose **Menu for the Button**. Then add the commands to it.

The **Table** and **Picture** tabs always have the same buttons.

**Context Menus** works the same way for the menus that open with a right-click. There is one for each kind of thing: node, text, link, image, table cell and others.

![The Context Menus page in Preferences](images/context-menus-preferences.png)

### Move nodes to a favourite place

You can add an item that moves the selected node to a place you use often, such as an "Archive" node:

1. In **Context Menus**, choose **Node** and press **+**.
2. Choose **Move to Parent**.
3. Select the node to move things to.

In a tab of the toolbar it becomes a button.

## Change the shortcuts

**Preferences > Keyboard Shortcuts** lets you choose the keys.

## Colours, icons and fonts

In **Preferences > General**, choose the **Light** or the **Dark** theme for the whole program.

The dark theme changes only how a page looks on your screen: a yellow highlight becomes a dark yellow, and black text becomes light. The document keeps its colours, so it looks the same as always in the light theme, in an export and on paper.

To change single colours of a theme:

1. Choose **File > Preferences > Open Preferences Directory**, and then close Morello.
2. Open `config.cfg` in a text editor. The colours are under `[theme_light]` and `[theme_dark]`.
3. Remove the `#` at the start of a line and write another colour, such as `accent=#8fb8ff`.
4. Save the file and start Morello.

To go back to the original colour, delete the line.

The fonts of the text, of monospace text and of the tree are in **Preferences > Format**. The size of the toolbar icons is in **Preferences > Toolbar**.

## Status bar

The status bar shows the cursor position, the node ID, tags, word count, size and number of subnodes of the page, and the zoom. The dates of the page are at the right end of the **Tree** tab. While images are read, it also shows [how many are done](text-in-images.md#when-images-are-read).
