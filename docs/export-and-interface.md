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
- **HTML** uses the page colours from your preferences. The page with the tree shows the node icons.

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

## Change the menus

Open the preferences (`Shift+Alt+P`) and go to the **Menu Bar** page. Choose a menu at the top. Then:

- press **+** to add an action, a separator or a submenu;
- press **-** to remove the selected line;
- drag a line to move it;
- use the arrows at the top to change the order of the menus;
- press the button at the bottom right to go back to the default menus.

![The Menu Bar page in Preferences](images/menu-bar-preferences.png)

**Context Menus** works the same way for the menus that open with a right-click. There is one for each kind of thing: node, text, link, image, table cell and others.

![The Context Menus page in Preferences](images/context-menus-preferences.png)

### Move nodes to a favourite place

You can add an item that moves the selected node to a place you use often, such as an "Archive" node:

1. In **Context Menus**, choose **Node** and press **+**.
2. Choose **Move to Parent**.
3. Select the node to move things to.

## Change the toolbar

Open **Preferences > Toolbar** and choose a **Tab** at the top: **Home**, **Insert**, **Nodes** or **View**. Then add, remove and move its buttons as you do with the menus. A separator starts a new group of buttons.

The **Table** and **Picture** tabs always have the same buttons.

**View > Show/Hide Toolbar** hides the toolbar. The menu bar and the toolbar are never both hidden: when you hide one, the other appears.

## Change the shortcuts

**Preferences > Keyboard Shortcuts** lets you choose the keys.

## Colours, icons and fonts

**Preferences > Theme** has a light and a dark theme for the tree and for the page, and lets you choose your own colours. It also has icons for light and for dark windows.

The fonts of the text, of monospace text and of the tree, and the size of the toolbar icons, are in **Preferences > Interface**.

## Status bar

The status bar shows the cursor position, the node ID, tags, word count, size, dates and number of subnodes of the page, and the zoom. While images are read, it also shows [how many are done](text-in-images.md#when-images-are-read).
