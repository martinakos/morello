---
title: Search and replace
nav_order: 8
---

# Search and replace

For a quick search in all the nodes, type in the field at the right end of the toolbar and press `Enter`. The button at the end of the field opens the search window with all the options.

| To search in | Use |
|:--|:--|
| The whole tree | `Ctrl+Shift+F` |
| The current node | `Ctrl+F` |
| Node names and tags | `Ctrl+T` |
| The whole tree, and replace | `Ctrl+Shift+H` |
| The current node, and replace | `Ctrl+H` |

They all open the same window. Type the text and press `Enter`:

![The search window with the matches for "garden" in five nodes](images/search-window.png)

The matches are listed under the name of their node, with the number of the line. Click a match to see it in its page. The window stays open while you work, and you can maximize it to see more matches. `Ctrl+Shift+A` opens it again with the last matches.

Search looks in the text, the tables, the names and tags of the nodes, the [drawings](drawing-canvases.md) and the [text in images](text-in-images.md).

## Search options

- **Aa** makes capital letters count, **ab** finds only whole words, and **.\*** reads the text as a [regular expression](https://en.wikipedia.org/wiki/Regular_expression).
- **All Nodes**, **With Subnodes** and **This Node** choose where to search. **With Subnodes** is the current node and all the nodes below it.
- **Filters** opens the rest of the options:

![The search window with the filters open](images/search-filters.png)

| Filter | What it does |
|:--|:--|
| Look in | Which parts of the document to search |
| Start Word | Finds the text only at the start of a word |
| Accent Insensitive | Finds *cafe* also in *café* |
| Override Exclusions | Also searches in the nodes that are excluded in their [properties](nodes.md#node-properties) |
| Several Words | Finds the words together, all of them in any order, or any of them |
| Created, Modified | Only nodes created or modified in some dates |

The number beside **Filters** is how many are in use.

## Replace

1. Click **Replace** in the search window.
2. Search for the text, and write the new one in **Replace with**. The list shows each line as it will be.
3. Clear the tick of the matches that must stay. The tick of a node is for all its matches, and **Select All** is for everything.
4. Press the button at the bottom, which says how many matches will be replaced.

![The search window with the old and the new word in each line](images/search-replace.png)

One undo (`Ctrl+Z`) takes back the whole replacement. Nodes that are read only do not change.

With **All Words** the search finds whole lines, which cannot be replaced. To replace several words at once, choose **Any Word**.

## Find a node or a command

- To go to a node by its name, use the [**Find a node**](nodes.md#find-a-node-by-its-name) field above the tree.
- To find a command by its name, use the [command palette](getting-started.md#find-a-command) (`Ctrl+Shift+P`).
