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
| **Tree** | Adding, moving and changing nodes, opening and closing all of them |
| **View** | The parts of the window, zoom and the timeline |
| **Table** | Appears when the cursor is in a [table](tables.md#size-alignment-borders-and-colours) |
| **Picture** | Appears when an [image](#images) is selected |

Back and forward between visited nodes, save, undo and redo are beside the **File** button. To search in all nodes, type in the field on the right and press `Enter`. The button at the end of the field opens the search window, where you can choose what to search for and where.

A button with a small arrow has a menu. The first entry is what the button does, and the other ones are similar commands: the arrow of **Copy**, for example, also has **Copy as Plain Text**.

In a narrow window the names of the buttons are hidden, and some groups become one button. Click it to see the buttons of the group.

Double-click a tab to hide the buttons. Click a tab to show them again.

A click on the Morello icon beside **File** opens the **Help** menu, which is also at the end of **File**. You can [change the buttons and the menus](export-and-interface.md#change-the-toolbar-and-the-menus).

## Nodes

Each page is a **node** in the tree on the left. A node can have subnodes. The two small buttons above the tree show all the subnodes, or hide them. The field next to them [finds a node by its name](#search). `Ctrl+[` hides the tree, and shows it again.

| To do this | Use |
|:--|:--|
| Add a node at the same level | **Tree > Add Node** (`Ctrl+N`) |
| Add a node inside the selected one | **Tree > Add Subnode** (`Ctrl+Shift+N`) |
| Change the name, icon, colour or tags | **Tree > Properties** (`F2`) |
| Move the selected node, or change its parent | **Move**, in the **Tree** tab, `Shift+Alt+arrow keys`, or drag it |
| Sort the nodes | **Sort**, in the **Tree** tab |
| Go back or forward between visited nodes | `Alt+Left`, `Alt+Right` |

**Wrap**, beside the alignment buttons in the **Home** tab, turns the wrapping of long lines on and off for the whole page. It is the same setting as **Wrap Lines** in the properties of the node, and it is saved with the node. Text can be aligned to the left, the center or the right of the window with and without it. **Justify** needs it, because it stretches the lines that go on in the next one. To have **Wrap Lines** ticked in every new node, tick **Wrap Lines in New Nodes** in **Preferences > Text**.

![A page with formatted text, a to-do list and a nested list](images/basics-page.png)

## Tags

Tags are words that you give to a node in its properties, such as `house` or `travel`. Type a tag and press `Enter`, or choose one that you have already used with the arrow at the end of the field. **Tags**, in the **Tree** tab, shows all the tags of the document. Choose one to see its nodes, and click a node to go to it.

## Text formatting

Select the text, then use the **Home** tab or a shortcut. The buttons of the **Home** tab show the format of the text at the cursor.

| Format | Shortcut |
|:--|:--|
| Bold, italic, underline, strikethrough | `Ctrl+B`, `Ctrl+I`, `Ctrl+U`, `Ctrl+E` |
| Headings 1 to 4 | `Ctrl+1` to `Ctrl+4` |
| Monospace | `Ctrl+M` |
| Text colour, background colour | `Shift+Alt+F`, `Shift+Alt+B` |
| Bulleted, numbered, to-do list | `Shift+Alt+L`, `Shift+Alt+N`, `Shift+Alt+T` |
| Remove the formatting | `Ctrl+Shift+R` |

In a list, press `Tab` to indent an item and `Shift+Tab` to move it back.

## Code

Text that you copy from a code editor or a web page keeps its colours when you paste it.

To colour code that you typed, select it, choose **Code...** in the list of styles in the **Home** tab, and choose the language. The colours are ordinary formatting. If you change the code, highlight it again.

To set code apart from the text, put it in a [table](tables.md) with one cell.

## Objects

The **Insert** tab adds these objects at the cursor:

| Object | Shortcut |
|:--|:--|
| Image | `Shift+Alt+I`, or paste it |
| Table | `Shift+Alt+H` (see [Tables](tables.md)) |
| LaTeX formula | `Shift+Alt+G` |
| Attached file | `Shift+Alt+E` |
| Link to a website, file, folder or node | `Ctrl+L` |
| Anchor, a place that a link can go to | `Shift+Alt+A` |
| Drawing canvas | `Shift+Alt+W` (see [Drawing canvases](drawing-canvases.md)) |

The tab also has a horizontal line, emoji, special characters and a timestamp.

### Table of contents

**TOC**, in the **Insert** tab, adds a list of links to the headings of the page, of the page and its subnodes, or of the whole tree. The headings need nothing else to be found.

The list does not change by itself. To update it, click inside the list and press **TOC** again: the new list takes its place.

Right-click an object to see its properties and actions.

### Images

Click an image to select it, and open the **Picture** tab. If the image has a link, a click opens the link: right-click the image to select it.

![The Picture tab](images/picture-tab.png)

- **Width** and **Height** are in pixels (**px**) or in a percentage of the original size (**%**). **Keep Shape** keeps the proportions.
- You can rotate, flip and crop the image, and add or remove its link.
- **Rescan** and **Highlight Text** are for the [text in images](text-in-images.md).

To crop an image, press **Crop**. Drag the sides of the frame, or draw a new one with the mouse. Press **Crop** again, or `Enter`, to keep what is inside. `Esc` or a click outside the image leaves it as it was.

The right end of the tab shows the original size, whether the text of the image has been read, and the dates. In a narrow window this is in the **Information** button.

An image from a file that is wider than the page is shown as wide as the page. It keeps all its pixels.

## Search

| To search in | Use |
|:--|:--|
| The whole tree | `Ctrl+Shift+F` |
| The current node | `Ctrl+F` |
| Node names and tags | `Ctrl+T` |
| The whole tree, and replace | `Ctrl+Shift+H` |
| The current node, and replace | `Ctrl+H` |

They all open the same window. Type the text and press `Enter`. The window lists the matches under the name of their node. Click a match to see it in its page. `Ctrl+Shift+A` opens the window again with the last matches.

- **Aa** makes capital letters count, **ab** finds only whole words, and **.\*** reads the text as a regular expression.
- **All Nodes**, **With Subnodes** and **This Node** choose where to search. **With Subnodes** is the current node and all the nodes below it.
- **Filters** has the rest: what to look in, such as names or drawings, several words in any order, and the dates of the nodes. The number beside **Filters** is how many are in use. **Override Exclusions** also searches in the nodes that are excluded in their properties.

### Replace

1. Click **Replace** in the search window.
2. Search for the text, and write the new one in **Replace with**. The list shows each line as it will be.
3. Clear the tick of the matches that must stay. The tick of a node is for all its matches, and **Select All**, above the list, is for everything.
4. Press the button at the bottom, which says how many will be replaced.

One undo (`Ctrl+Z`) takes back the whole replacement. Nodes that are read only do not change.

![The search window with Replace, and one match without its tick](images/search-dialog.png)

### Find a node or an action

`Ctrl+Shift+P` opens the command palette, where you can find any action by name.

To go to a node by its name, type a part of the name in the **Find a node** field, above the tree. `Ctrl+Shift+G` puts the cursor in the field, and so does a letter typed in the tree. The tree then shows only the nodes with all the words that you type, and the nodes above them. `Up` and `Down` choose one of the nodes, `Enter` opens it, and `Esc` shows the whole tree again.

## Zoom

Hold `Ctrl` and turn the mouse wheel, press `Ctrl++` and `Ctrl+-`, or use **-** and **+** at the right end of the status bar. Text, images and tables change size together. `Ctrl+0`, or a click on the number between **-** and **+**, goes back to the normal size. The **View** tab has the same buttons.

## Spelling

**Spelling**, in the **Home** tab (`Shift+Alt+S`), underlines the words that are not in the dictionary. Right-click one to see suggestions, add it to your dictionary or ignore it. Choose the language in **Preferences > Text**.

On Linux the dictionaries are the Hunspell ones of the system, such as the package `hunspell-en-us`. The Windows and macOS versions bring some with them.

## Preferences

Open the preferences with `Shift+Alt+P`, or with **File > Preferences > Preferences**. In this help, **Preferences > Timeline** means the Timeline page of that window.

## Saving

`Ctrl+S` saves the document. It is also saved automatically every 10 minutes when something has changed.

Before a document is saved, a copy of the file goes to its backups. They are hidden files next to the document, with names like `.notes.ctbx~`.

You can change how often the document is saved, how many backups to keep and their folder in **Preferences > General**.
