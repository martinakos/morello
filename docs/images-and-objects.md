---
title: Images, links and other objects
nav_order: 5
---

# Images, links and other objects

The **Insert** tab adds an object at the cursor:

![The Insert tab](images/insert-tab.png)

| Object | Shortcut |
|:--|:--|
| [Image](#images) | `Alt+Shift+I`, or paste it |
| [Table](tables.md) | `Alt+Shift+H` |
| [Attached file](#attached-files) | `Alt+Shift+E` |
| [Drawing canvas](drawing-canvases.md) | `Alt+Shift+W` |
| [Link](#links) | `Ctrl+L` |
| [Anchor](#anchors) | `Alt+Shift+A` |
| [Table of contents](#table-of-contents) | |
| [LaTeX formula](#latex-formulas) | `Alt+Shift+G` |
| Symbol, emoji | |
| Timestamp, the date and time now | `Alt+Shift+M` |
| Horizontal line | |

Right-click an object to see what you can do with it. This page has a formula and an attached file:

![A page with a formula, code and an attached file](images/objects.png)

You can also drop files on a page. An image file becomes an image, another file is attached, and a folder becomes a link.

## Images

Paste an image, drop it on the page, or press **Image**. An image that is wider than the page is shown as wide as the page, and keeps all its pixels.

A screenshot that you paste is as big on the page as it was on the screen. If your screen is scaled, its size in the **Image** tab is then less than 100%. For example, it is 75% on a screen scaled to 133%.

Click an image to select it, and open the **Image** tab. If the image has a link, a click opens the link: right-click the image to select it.

![The Image tab](images/picture-tab.png)

- **Width** and **Height** are in pixels (**px**) or in a percentage of the original size (**%**). **Keep Shape** keeps the proportions.
- You can rotate, flip and [crop](#crop-an-image) the image, and add or remove its link.
- **Scan Text** and **Highlight Text** are for the [text in images](text-in-images.md).
- **Save As** saves the image in a file.

The right end of the tab shows the original size, whether the text of the image has been read, and the dates. In a narrow window this is in the **Information** button.

The menu of the image has the most common commands:

![The menu of an image](images/picture-menu.png)

### Crop an image

1. Press **Crop** in the **Image** tab, or choose **Crop Image** in the menu of the image.
2. Drag the sides of the frame, or draw a new one with the mouse.
3. Press **Crop** again, or `Enter`, to keep what is inside.

`Esc` or a click outside the image leaves it as it was.

![An image with the crop frame around a tram](images/crop.png)

## Links

Select the text for the link and press **Link** (`Ctrl+L`). A link can go to:

- a **website**;
- a **file** or a **folder** on your computer;
- a **node** of the document, or a heading or an anchor in it. Choose it in **Place in the Page**.

![The Link window, with a node to link to](images/link-window.png)

Click a link to open it. Right-click it to change, copy or remove it. `Ctrl+L` on a link changes it too.

**Copy Link to Node**, in the menu of a node, copies a link that you can paste in any page.

## Anchors

An anchor is a place in a page that a link can go to. Put the cursor there, press **Anchor** and type a name. The name then appears in **Place in the Page** of the **Link** window. Headings are in that list without an anchor.

## Table of contents

**TOC** adds a list of links to the headings. You choose between the headings of this page, of the page and its subnodes, or of the whole tree.

![A table of contents at the top of a page](images/toc.png)

The list does not change by itself. To update it, click inside the list and press **TOC** again: the new list takes its place.

## LaTeX formulas

Press **LaTeX**, write the formula and press **Insert**. A click on **Tutorial** or **Reference** opens a page about LaTeX in your browser. To change a formula, double-click it.

![The LaTeX window](images/latex-window.png)

Morello needs a LaTeX program on your computer to draw the formula. On Debian and Ubuntu install the packages `texlive-latex-base` and `dvipng`. On a Mac install [MacTeX](https://www.tug.org/mactex/).

## Attached files

**File** puts a copy of a file in the document. Double-click it to open it with the program of your system. Morello notices when you save the file in that program, and updates the copy in the document, also when you have moved it to another page. If it is not in the document any more, Morello tells you where the changed file is, so that you can keep it.

Right-click the file to save it in a folder or to rename it.

A file can have up to 10 MB. You can change this in **Preferences > Text**.
