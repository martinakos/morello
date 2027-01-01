---
title: Undo, redo and the timeline
nav_order: 9
---

# Undo, redo and the timeline

Undo reverses your last steps in this session. The timeline is a history of edits that is kept when you close the program, and it shows you changes without altering the document.

## Undo and redo

`Ctrl+Z` undoes the last step and `Ctrl+Y` redoes it. The buttons are beside **File**.

Undo covers text, formatting, images, tables, drawings and changes to the tree, such as adding, moving or deleting a node. There is one list for the whole document, so undo can take you back to another node.

When you type, each word is one step.

### Undo several steps

Press the small arrow beside the undo or redo button to see the list of steps. The newest is at the top. Click a step to undo it and all the steps above it.

![The list of undo steps](images/undo-list.png)

The number in brackets is the ID of the node that was changed. The status bar shows the ID of the current node.

The list keeps the last 100 steps, and it is empty when you open a document. Locking a [password-protected area](password-protection.md#undo-and-redo) removes the steps made in it.

## Timeline

The timeline lists the edits you made, and can replay each of them. It helps you remember what you were working on.

### Open it

Press **Timeline**, in the **View** tab (`Ctrl+]`). The same hides it.

To stop recording, open the preferences (`Alt+Shift+P`), go to the **Timeline** page and untick **Enable Timeline**.

![The timeline panel on the right side of the window](images/timeline-panel.png)

Each entry has the name of a node, with the newest entry at the top. Edits made one after another on the same node are the actions of one entry, and **Operation** shows how many there are. A node that you only opened is listed as **Visited**. Undo and redo steps are listed too.

When you do the same thing five times or more in a row, it is listed as one action. For example, 20 new lines are listed as `Newline × 20`. Each word you type is an action of its own.

### Go back to a node

Click an entry to open its node. This is a quick way to move between the nodes you visited or changed. It does not replay anything.

The click also unfolds the entry, so you see its actions below it. Here, a click on **Kitchen refit** opened the node and unfolded its 7 actions:

![The entry Kitchen refit unfolded, with its seven actions listed below it](images/timeline-unfolded.png)

Only one entry is unfolded at a time. Click it again to fold it. When you edit a node, its entry at the top unfolds by itself, so your latest actions are usually in view.

### Replay a change

Click one of the actions of an unfolded entry. An action with several steps, such as `Newline × 20`, is replayed as one change. The program opens the node and switches between the content before and after the change a few times, with the changed part highlighted. Then the node goes back to how it is now. The document is not changed.

![A replay of the last box being added to a drawing](images/timeline-replay.gif)

You can scroll the page during a replay, or change its zoom with `Ctrl` and the mouse wheel. The replay stops as soon as you press a key, click somewhere else than on a scroll bar, or use a command, so you can go on working at once.

### Settings

![The Timeline page in Preferences](images/pref-timeline.png)

| Setting | What it does |
|:--|:--|
| Retention | How many days to keep entries. Only days when you use the program count. 0 keeps them for ever |
| Replay cycles | How many times a replay switches between before and after |
| Highlight Color | The colour of the changed part in a replay |
| Show Node Icons | Shows the icons of the nodes in the list |
| Show Visited Nodes | Also lists the nodes you open, so you can go back to pages you only read |
| Clear Timeline | Deletes the whole history |

### Where it is stored

The timeline is a separate file next to the document, with `.timeline` added to its name. If you copy only the document, the copy has no history.

A problem with this file does not affect the document. If the file cannot be read or written, for example because another program is using it, Morello tells you once and tries again at each save. If it is damaged, Morello gives it a new name that ends in `.timeline.damaged_` and the date, tells you the name, and starts a new file.

{: .warning }
The timeline file is not encrypted, and it contains text you typed. It does not contain text from [password-protected areas](password-protection.md#protected-areas-in-the-timeline): changes there are listed only as **Protected**.
