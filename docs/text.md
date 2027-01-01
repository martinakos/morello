---
title: Text, lists and code
nav_order: 4
---

# Text, lists and code

Every page holds formatted text, so there is no type of page to choose.

![The Home tab](images/home-tab.png)

## Text formatting

Select the text, then use the **Home** tab or a shortcut. The buttons show the format of the text at the cursor.

| Format | Shortcut |
|:--|:--|
| Bold, italic, underline, strikethrough | `Ctrl+B`, `Ctrl+I`, `Ctrl+U`, `Ctrl+E` |
| Headings 1 to 4 | `Ctrl+1` to `Ctrl+4` |
| Small text | `Ctrl+7` |
| Monospace | `Ctrl+M` |
| Subscript, superscript | `Ctrl+8`, `Ctrl+9` |
| Text colour, highlight colour | `Alt+Shift+F`, `Alt+Shift+B` |
| Lower case, upper case | `Ctrl+W`, `Ctrl+Shift+W` |
| Remove the formatting | `Ctrl+Shift+R` |

The list at the start of the group has the headings and the other styles:

![The list with Normal, Heading 1 to 4, Small and Code](images/style-list.png)

You can choose a colour from the palette, add your own with **+**, or press **Remove** to take the colour off the text:

![The window to choose a colour](images/colour-window.png)

Text that you type or paste at the start of a line takes the heading, alignment and indent of the line.

To use the same format in another place, click the formatted text and press **Copy Format**. Then select the other text and press **Apply Format** (`F7`). **Apply Format** also repeats the last format that you used.

A triple click selects a line. To select the whole paragraph instead, tick **At Triple Click Select the Whole Paragraph** in **Preferences > Text**.

## Lists

| List | Shortcut | Or type at the start of a line |
|:--|:--|:--|
| Bulleted | `Alt+Shift+L` | `*` and a space |
| Numbered | `Alt+Shift+N` | |
| To-do | `Alt+Shift+T` | `[]` and a space |

![A page with headings, a to-do list, a numbered list and links](images/lists.png)

- `Enter` starts the next item. `Enter` on an empty item ends the list.
- `Shift+Enter` starts a new line in the same item.
- `Tab` indents an item, and `Shift+Tab` moves it back.
- Click the box of a to-do item to tick it. `Ctrl+Space` does the same for the line with the cursor.

## Alignment and wrapping

The alignment buttons put a paragraph on the left, in the center or on the right of the window.

**Wrap** makes long lines continue in the next line, for the whole page. It is saved with the node. To have it in every new node, tick **Wrap Lines in New Nodes** in **Preferences > Text**.

**Justify** stretches the lines to the full width of the page. It needs **Wrap**.

## Rows

These work on the line with the cursor, or on all the selected lines:

| To do this | Shortcut |
|:--|:--|
| Cut, copy the row | `Alt+Shift+X`, `Alt+Shift+C` |
| Delete the row | `Ctrl+K` |
| Duplicate the row | `Ctrl+D` |
| Indent the paragraph, move it back | `Ctrl+>`, `Ctrl+<` |

## Copy and paste

Text that you paste from a web page or another program keeps its formatting, images and tables. To paste only the text, use **Paste as Plain Text** (`Ctrl+Shift+V`), under the arrow of **Paste**.

## Code

Text that you copy from a code editor or a web page keeps its colours when you paste it.

To colour code that you typed:

1. Select the code.
2. Choose **Code...** in the list of styles in the **Home** tab.
3. Choose the language and press **OK**.

![The window to choose the language of the code](images/highlight-code.png)

The colours are ordinary formatting. If you change the code, highlight it again.

To set code apart from the text, put it in a [table](tables.md) with one cell.

## Symbols while you type

When you type one of these and then a space, Morello replaces it:

| Type | Get | Type | Get | Type | Get |
|:--|:--|:--|:--|:--|:--|
| `-->` | → | `<--` | ← | `<->` | ↔ |
| `==>` | ⇒ | `<==` | ⇐ | `<=>` | ⇔ |
| `(c)` | © | `(r)` | ® | `(tm)` | ™ |

Straight quotes become curly quotes. You can turn both off in **Preferences > Text**.

A web address becomes a link when you type a space or `Enter` after it. The name of a node in double brackets, such as `[[Garden plan]]`, becomes a link to that node.

For other characters, use **Symbol** and **Emoji** in the **Insert** tab. The emoji window has a search field. You can change the list of symbols in **Preferences > Text**.

![The emoji window with the word "heart" in its search field](images/emoji.png)

## Spelling

**Spelling**, the last button of the **Home** tab (`Alt+Shift+S`), underlines the words that are not in the dictionary. Right-click one to choose a suggestion, add the word to your dictionary or ignore it.

![A wrong word with a red line, and its menu with suggestions](images/spelling.png)

Choose the language in **Preferences > Text**. On Linux, Morello uses the Hunspell dictionaries of the system. On Debian and Ubuntu each language is a package, such as `hunspell-en-gb` or `hunspell-es`. On Windows and macOS, Morello brings dictionaries for 17 languages.
