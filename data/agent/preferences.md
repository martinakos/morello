# Preferences

`get_preferences` returns Morello preferences that help match the user's style, each with a short description. It only reads them; no tool changes preferences.

Sections: `fonts`, `colors` (page background, monospace and link colors), `lists` (bullet, to-do and table of contents characters), `tables` (default rows, columns, column width, line wrapping), `editor` (tab width, timestamp format).

Use them, for example, to:

- give new tables the user's usual column width;
- pick text colors that read well on the page background;
- write timestamps in the user's format.

Proxy credentials, recent documents and the like are never returned.
