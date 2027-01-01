---
title: Import, export and print
nav_order: 13
---

# Import, export and print

## Import

**File > Import** adds nodes to the open document from:

- another Morello or CherryTree SQLite document;
- a plain text, HTML or Markdown file;
- a folder with such files. The folders become nodes.

Links between the nodes of the other document go to the imported nodes. A link to a node that was not imported is removed, and its text stays.

HTML and Markdown files can have pictures beside them: they are imported too. If files or pictures could not be read, a message at the end names them.

You can undo an import like any other change.

The import leaves out the content of the [password-protected areas](password-protection.md) of the other document. You are warned first and can cancel.

To put the data of a CSV file in a table, press **From CSV File** in the [Insert Table](tables.md#insert-a-table) window.

## Export to PDF and HTML

1. Choose **File > Export**, then the format.
2. Choose what to export: the selected text, the selected node, the node and its subnodes, or the whole tree.
3. Choose the options and press **OK**.

![The window to choose the nodes to export](images/export-window.png)

PDF and HTML look like the page in the editor. They keep tables, drawing canvases, paragraph alignment and links between nodes.

- A **PDF**, a print or an **HTML** export of a large document takes a while. The status bar shows how far it is. **Stop** beside it, or `Esc`, ends it.
- **PDF** is always made at 100% size, whatever the zoom. A table that is too wide for the page is made smaller, and the text around it keeps its size.
- **Drawing canvases** are over the same text, picture or table row as in the window, in a PDF and in a print. In HTML they come after the text of their page.
- **HTML** uses the page colours of the light theme. All the nodes can be in one page, with **Single File**, or each node in a page of its own, with the tree beside it. The export is always a folder, because the pictures, the attached files and the styles are files of their own. You choose its name and place.

![The HTML export of a document in a web browser, with the tree on the left](images/html-export.png)

You can also export to plain text, or to another Morello document.

{: .note }
The content of locked [password-protected areas](password-protection.md) is left out. Unlock them first if you need it.

When the export has content of an **unlocked** area, Morello asks you first, as the exported files are not encrypted. **No** exports nothing. Print and the CSV file of a table ask the same.

An export to a Morello document is different. An area that you export with its subnodes stays protected with the same password, also when it is locked. The page of an unlocked area on its own, or a node from inside the area, is exported **without encryption**. Morello asks you first.

## Print

**File > Print** (`Ctrl+P`) prints the same pages as the PDF export. Choose the paper and the margins in **File > Page Setup**.

## Export from the command line

```sh
morello notes.ctbx --export_to_pdf_dir ~/export
morello notes.ctbx --export_to_html_dir ~/export
morello notes.ctbx --export_to_txt_dir ~/export
```

Add `--export_overwrite` to replace files that already exist. The exit code is 1 when something could not be exported. Password-protected areas are always locked here, so their content is left out.

These options open a document at a node:

| Option | What it does |
|:--|:--|
| `--node "Garden plan"` | Selects the node with this name |
| `--node-id 3` | Selects the node with this ID, which the status bar shows |
| `--anchor "Beds"` | Goes to an anchor of the node |
| `--new_window` | Opens the document in a new window |

For all the options, run `morello --help`.
