---
title: Tables
nav_order: 4
---

# Tables

A cell of a table works like a small page. It can hold formatted text, lists, images, links, anchors, LaTeX formulas and attached files. A cell cannot hold another table or a table of contents.

![A table with a coloured header, bold and italic text, and a link](images/rich-table.png)

## Insert a table

1. Choose **Insert > Insert Table** (`Shift+Alt+H`).
2. Set the number of rows and columns.
3. Press **OK**.

![The Insert Table window](images/insert-table.png)

To fill the table from a CSV file, tick **Import from CSV File**.

If you select something before you insert the table, it goes into the first cell.

**Min Width** and **Min Height** are the smallest size of the cells. A cell grows when its content needs more space.

## Edit the cells

Click a cell and type. The **Home** and **Insert** tabs, the **Format** and **Insert** menus and the shortcuts work as they do on the page. Undo and redo work too.

Lists work inside cells. In a list, `Tab` indents an item and `Shift+Tab` moves it back.

![Bulleted, numbered and to-do lists inside table cells](images/table-lists.png)

## Rows and columns

Click a cell and use **Add Row**, **Add Column**, **Row** and **Column** in the **Table** tab to add, cut, copy, paste, delete or move them. The same actions are in the menu that opens when you right-click a cell, and in **Edit > Table**.

![The menu that opens when you right-click a cell](images/table-menu.png)

| Action | Shortcut |
|:--|:--|
| Add a row | `Ctrl+,` |
| Delete the row | `Shift+Alt+Q` |
| Move the row up, down | `Ctrl+Shift+J`, `Ctrl+J` |
| Move the column left, right | `Ctrl+Shift+B`, `Ctrl+Shift+M` |

## Size, alignment, borders and colours

1. Click the cell you want to change. To change a row or a column, click any cell in it.
2. Open the **Table** tab.
3. Set **Apply to** to **Cell**, **Row**, **Column** or **Table**.
4. Change the values. The table changes at once.

![The Table tab](images/table-tab.png)

The tab shows the values of the cell with the cursor. A width always changes a whole column, and a height a whole row. `Enter` or `Esc` in a number field goes back to the cell.

**Fill** sets the background colour of the cells. **Sort** sorts the rows. **Table** has the commands for the whole table.

### Change several values at once

1. Click a cell.
2. Right-click and choose **Edit Table Properties**.
3. In the section you need, set **Apply to** to **Cell**, **Row**, **Column** or **Table**.
4. Choose the values and press **OK**.

A section stays as it is while its **Apply to** is **None**, so you can change several sections at once.

![The Edit Table Properties window](images/table-properties.png)

| Section | What it changes | Applies to |
|:--|:--|:--|
| Column Width | The smallest width | Column, table |
| Row Height | The smallest height | Row, table |
| Text Alignment | Left, center or right; top, middle or bottom | Cell, row, column, table |
| Text Reflow | Whether long lines wrap | Cell, row, column, table |
| Border | Width and colour | Cell, row, column, table |
| Background | Cell colour | Cell, row, column, table |

## Export

[PDF and HTML export](export-and-interface.md#export-to-pdf-and-html) keep the formatting, sizes and alignment of tables. **Export to CSV File**, in the menu of the table, saves only the text of the cells, for a spreadsheet. If the table has images, other objects or links, you are told what will be left out.
