# Architecture: Document Model, Commands and Text Engine

The document is held in memory by a model without user interface. Every change is a command that can be undone. The text on the screen is a view of the model.

```
CtTextView, CtTableRich, ...          what the user sees and edits
      │  signals          ▲  rebuilt by undo and redo
      ▼                   │
CtTextBuffer ───── CtCommandBridge ───── CtCommandManager (undo and redo stacks)
                          │
                          ▼
                   CtDocumentModel (pages: CtNodeModel, content: CtNodeContent)
                          │
                          ▼
                   CtStorageSqlite (.ctbx)
```

---

## Document Model

In `morello_core`, which links only to QtCore and QtNetwork. It can be created and tested without a window.

- **CtDocumentModel**: tree of `CtNodeModel` objects, with an observer interface (`CtDocumentObserver`) that tells about changes
- **CtNodeModel**: properties of a page (`CtNodeProps`), its `CtNodeContent` and its drawing canvases
- **CtNodeContent**: the content of a page as a list of `CtContentElement`, each one a `CtTextSpan` or a `CtWidgetDesc`. Has `insertText`, `deleteRange`, `applyFormat`, `insertWidget` and others
- **CtTextSpan**: a text with one format, which is a map of attributes such as `weight` or `foreground`
- **CtWidgetDesc**: the data of an object: image, anchor, LaTeX, embedded file, horizontal line or table. A table keeps its cells in `richTableData`
- **CtCellContent**: the content of a cell: texts, and the objects between them

The methods that change a `CtNodeContent` return what undo needs: `deleteRange()` returns the deleted elements, `applyFormat()` the values before.

XML is made only for files, the clipboard, the timeline and the AI agent server.

### Offsets

Offsets in memory are positions of a `QString`, where an emoji counts as two. Offsets in files are characters. `CtFileOffset` is the type of the second kind, and `CtOffset` and `CtXmlOffsets` convert where data enters or leaves the program.

### Objects of older documents

`convertOldObjects()` in `ct_table_style.cc` turns code boxes and plain tables into rich tables. It runs on every way into the program: opening, pasting, unlocking a protected area, and the agent server.

---

## Commands

- **CtCommand**: base class with `execute()`, `undo()` and `redo()`, the page it belongs to, and the position of the cursor before and after
- **CompoundCommand**: several commands as one step
- **CtCommandManager**: the undo and redo stacks, for the whole document

| Commands | File |
|---|---|
| `InsertTextCommand`, `DeleteRangeCommand`, `ApplyFormatCommand`, `RemoveFormatCommand`, `TextEditCommand` | `ct_text_commands` |
| `InsertWidgetDeltaCommand`, `ModifyWidgetDeltaCommand`, `EditRichCellCommand` | `ct_widget_commands` |
| Pages: add, delete, move, sort, properties | `ct_node_commands` |
| Strokes and canvases | `ct_drawing_commands` |

A command keeps only what changed, for example the text inserted and its place. For pasting and other changes of several kinds at once only the page before and after is known: `TextEditCommand` compares them and keeps the part that is different, as a `CtContentEdit`. `EditRichCellCommand` does the same for a cell of a table.

The data of a picture, a file or a formula is a `CtContentData`. All the copies of an object share it, so a command or a copy of a page does not copy the pictures. In the timeline, a picture that is in the page before and after a change is not written: the entry has its hash, and the replay takes it from the page.

**CtTextEditSession** turns typing into commands. It listens to the signals of a `CtTextBuffer` (insert, erase, apply and remove a tag) and joins what is typed into one step, which ends at a word, a change of page, a save or another action.

**CtDeltaEngine** writes a command as text for the timeline, and applies such a text forwards or backwards to a content. The replay of the timeline uses it.

---

## Bridge

**CtCommandBridge** connects the view with the model and the commands. It owns the model, the command manager and the sessions of the page and of the cell being edited.

- `BridgeOp` says what is in progress: nothing, capturing a paste, a cut or a format, an object being edited, an undo, a redo, or a command on pages. It makes sure that a change goes in one direction only
- While the user edits, the signals of the buffer change the model
- In undo and redo the commands change the model, and `BridgeObserver` updates the buffer and the tree
- `ct_buffer_converter` converts: `buildContentFromBuffer()` and `buildBufferFromContent()` for a page, `buildCellFromBuffer()` and `buildBufferFromCell()` for a cell

---

## Text Engine

- **CtTextBuffer**: the text of a page or of a cell, over a `QTextDocument`. Every change of the text goes through it. The undo of Qt is off
- **CtTextTag, CtTextTagTable**: named formats. A character has one number, the set of its tags, so any number of tags can be on the same character
- **CtTextIter**: a position in the text
- **CtTextView**: a `QTextEdit` that draws the text and moves the cursor. Keys, pasting and dropping go to the buffer
- **CtChildAnchor**: the place of an object, which is one character. Its data is a `CtWidgetDesc`
- **CtObjectHost**: puts the widgets of the objects (`CtAnchoredWidget`) over their places, and moves them with the text

Typed text takes a format only when the characters on both sides have it. The same rule holds for pasted text and for objects.

### Tables

`CtTableRich` is a widget with a `CtTextView` and a `CtTextBuffer` for each cell. It paints the background and the borders. All changes of rows, columns and look are made on the `CtWidgetDesc` by `CtTableOps`, which has no user interface. The menu and the agent server use the same functions.

---

## Storage

`CtStorageControl` saves only the pages that changed, in one SQLite file. The timeline is in a file beside it.

A protected area is one encrypted piece of data in the table `protected_area`. The pages under its root have no rows of their own. `CtProtectedAreas` encrypts an area again only when something in it has changed. The table `protected_max_id` has the highest number of a page in the areas, so that a new page does not get the number of one that is encrypted.
