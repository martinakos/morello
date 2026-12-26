# Morello

Morello is a hierarchical note-taking application built with Qt. It is based on [CherryTree DocModel](https://github.com/martinakos/cherrytree-docmodel), which is a fork of [CherryTree](https://github.com/giuspen/cherrytree) by Giuseppe Penone and Evgenii Gurianov.

## Features

- Rich text pages in a tree, stored in one SQLite document
- Images, rich tables, attached files, links, anchors, lists and LaTeX formulas
- Drawing canvases over the text
- Undo and redo of every change, and a timeline that records and replays them
- Password-protected areas
- Spell checking
- Export to PDF, HTML and plain text, and printing
- Import of HTML, Markdown, plain text and CherryTree SQLite documents
- Text recognition in images (OCR)
- Access for AI agents

## Documents

Morello opens and saves `.ctbx` documents, the SQLite format of CherryTree DocModel, and opens the `.ctb` documents of CherryTree. To use a document in another format, open it in CherryTree DocModel and choose **Save As** with the SQLite format.

## Building

See [BUILDING.md](BUILDING.md).

## Licence

GPL version 3 or later. See [license.txt](license.txt).
