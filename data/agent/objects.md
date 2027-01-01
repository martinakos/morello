# Embedded objects

A node can hold tables, images, LaTeX formulas, anchors and attached files. Older documents can also have horizontal lines. `read_node` lists them in `objects`, and the text shows each as a `⟦#index kind …⟧` block.

## Pointing at an object

Every object tool takes `object_index` **and** `expect_kind`, both from `read_node`. An index changes when an object is inserted or removed before it; if the object at that index is of another kind, the tool refuses and you must read the node again. Every tool that changes objects returns the node's new `objects` list.

Kinds: `table`, `image`, `latex`, `anchor`, `file`, `horizontal_line`.

## insert_object

`position` is `end` (default), `start`, `after` or `before`; the last two need `anchor_text`, which must occur once.

| Kind | properties | content |
|---|---|---|
| `table` | `rows`: array of arrays of cell text in inline Markdown (`**bold**`, `_italic_`, `` `code` ``, links); row 0 is the header | |
| `code` | `language` (a name such as `Python`, `C++`, `Bash`, `JSON`; without it the code has no colors), `width` (pixels) | the code |
| `image` | `path` (local file), `width` / `height` (display size), `link` | |
| `latex` | | the LaTeX source |
| `anchor` | `name` | |
| `file` | `path` (local file, attached into the document) | |

All kinds take `justification` (`left`, `center`, `right`).

Images and files come from local paths only. URLs are refused: download the file yourself first. Files over 20 MB, private keys and files in `~/.ssh`, `~/.gnupg` and the Morello configuration are refused; a file outside the home folder asks the user.

## Code

`code` inserts a table of one cell with the code in a monospace font and the colors of its language. From then on it is a `table`: change the code with `edit_table` and `set_cell`, giving `language` again.

## update_object

- image: `path` (a new picture, which asks the user because the old one goes), `width` and/or `height` (display size; with one side given the other keeps the proportions), `link`.
- latex: `content`. anchor: `name`.
- Tables use `edit_table` (topic `tables`).

## delete_object

The user confirms in Morello. Replacing a node's whole content with `set_node_content` also counts as deleting the objects it drops.
