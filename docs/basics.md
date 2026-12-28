---
title: Basics
nav_order: 2
---

# Basics

## The toolbar

The commands are in the tabs at the top of the window:

| Tab | What it has |
|:--|:--|
| **File** | A button that opens all the menus of the program |
| **Home** | Clipboard, text formats, lists and alignment |
| **Insert** | Images, tables, drawings, links and other objects |
| **Nodes** | Adding, moving and changing nodes, opening and closing all of them |
| **View** | The parts of the window, zoom and the timeline |
| **Table** | Appears when the cursor is in a [table](tables.md#size-alignment-borders-and-colours) |
| **Picture** | Appears when an [image](#images) is selected |

Back and forward between visited nodes, save, undo and redo are beside the **File** button. To search in all nodes, type in the field on the right and press `Enter`. The button at the end of the field opens the search window, where you can choose what to search for and where.

In a narrow window the names of the buttons are hidden, and some groups become one button. Click it to see the buttons of the group.

Double-click a tab to hide the buttons. Click a tab to show them again.

The menu bar is hidden at first. **View > Show/Hide Menubar** (`F12`) shows it.

## Nodes

Each page is a **node** in the tree on the left. A node can have subnodes. The two small buttons above the tree show all the subnodes, or hide them. The field next to them [finds a node by its name](#search). `Ctrl+[` hides the tree, and shows it again.

| To do this | Use |
|:--|:--|
| Add a node at the same level | **Tree > Add Node** (`Ctrl+N`) |
| Add a node inside the selected one | **Tree > Add Subnode** (`Ctrl+Shift+N`) |
| Change the name, icon, colour or tags | **Tree > Change Node Properties** (`F2`) |
| Move the selected node | `Shift+Alt+arrow keys`, or drag it |
| Sort the nodes | **Sort**, in the **Nodes** tab |
| Go back or forward between visited nodes | `Alt+Left`, `Alt+Right` |

Long lines in a node wrap when **Wrap Lines** is ticked in its properties. Text on the page can be aligned to the center or the right only when it is ticked. To have it ticked in every new node, tick **Wrap Lines in New Nodes** in **Preferences > Text**.

![A page with formatted text, a to-do list and a nested list](images/basics-page.png)

## Tags

Tags are words that you give to a node in its properties, such as `house` or `travel`. **Tree > Browse Tags** shows all the tags of the document. Choose one to see its nodes, and click a node to go to it.

## Text formatting

Select the text, then use the **Home** tab, the **Format** menu or a shortcut. The buttons of the **Home** tab show the format of the text at the cursor.

| Format | Shortcut |
|:--|:--|
| Bold, italic, underline, strikethrough | `Ctrl+B`, `Ctrl+I`, `Ctrl+U`, `Ctrl+E` |
| Headings 1 to 6 | `Ctrl+1` to `Ctrl+6` |
| Monospace | `Ctrl+M` |
| Text colour, background colour | `Shift+Alt+F`, `Shift+Alt+B` |
| Bulleted, numbered, to-do list | `Shift+Alt+L`, `Shift+Alt+N`, `Shift+Alt+T` |
| Remove the formatting | `Ctrl+Shift+R` |

In a list, press `Tab` to indent an item and `Shift+Tab` to move it back.

## Code

Text that you copy from a code editor or a web page keeps its colours when you paste it.

To colour code that you typed, select it, choose **Format > Highlight as Code** and choose the language. The colours are ordinary formatting. If you change the code, highlight it again.

To set code apart from the text, put it in a [table](tables.md) with one cell.

## Objects

The **Insert** menu adds these objects at the cursor:

| Object | Shortcut |
|:--|:--|
| Image | `Shift+Alt+I`, or paste it |
| Table | `Shift+Alt+H` (see [Tables](tables.md)) |
| LaTeX formula | `Shift+Alt+G` |
| Attached file | `Shift+Alt+E` |
| Link to a website, file, folder or node | `Ctrl+L` |
| Anchor, a place that a link can go to | `Shift+Alt+A` |
| Drawing canvas | `Shift+Alt+Y` (see [Drawing canvases](drawing-canvases.md)) |

The menu also has a horizontal line, emoji, special characters, a timestamp and a table of contents.

Right-click an object to see its properties and actions.

### Images

Click an image to select it, and open the **Picture** tab. If the image has a link, a click opens the link: right-click the image to select it.

![The Picture tab](images/picture-tab.png)

- **Width** and **Height** are in pixels. **Keep Shape** keeps the proportions.
- You can rotate, flip and crop the image, and add or remove its link.
- **Read Text** and **Show Text** are for the [text in images](text-in-images.md).

In **Image Properties**, in the menu of the image, you can also set the size as a percentage.

## Search

| To search in | Use |
|:--|:--|
| The current node | `Ctrl+F` |
| Several nodes, or the whole tree | `Ctrl+Shift+F` |
| Node names and tags | `Ctrl+T` |
| The current node, and replace | `Ctrl+H` |

`F3` goes to the next match and `F4` to the previous one. `Ctrl+Shift+P` opens the command palette, where you can find any action by name.

To go to a node by its name, type a part of the name in the **Find a node** field, above the tree. `Ctrl+Shift+G` puts the cursor in the field, and so does a letter typed in the tree. The tree then shows only the nodes with all the words that you type, and the nodes above them. `Up` and `Down` choose one of the nodes, `Enter` opens it, and `Esc` shows the whole tree again.

## Zoom

Hold `Ctrl` and turn the mouse wheel, press `Ctrl++` and `Ctrl+-`, or use **-** and **+** at the right end of the status bar. Text, images and tables change size together. `Ctrl+0`, or a click on the number between **-** and **+**, goes back to the normal size. The **View** tab has the same buttons.

## Spelling

**Tools > Enable/Disable Spell Check** (`Shift+Alt+S`) underlines the words that are not in the dictionary. Right-click one to see suggestions, add it to your dictionary or ignore it. Choose the language in **Preferences > Text**.

On Linux the dictionaries are the Hunspell ones of the system, such as the package `hunspell-en-us`. The Windows and macOS versions bring some with them.

## Preferences

Open the preferences with `Shift+Alt+P`, or with **File > Preferences > Preferences**. In this help, **Preferences > Timeline** means the Timeline page of that window.

## Saving

`Ctrl+S` saves the document. It is also saved automatically every 10 minutes when something has changed.

Before a document is saved, a copy of the file goes to its backups. They are hidden files next to the document, with names like `.notes.ctbx~`.

You can change how often the document is saved, how many backups to keep and their folder in **Preferences > Miscellaneous**.
