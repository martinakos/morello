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

The list keeps the last 100 steps, and it is empty when you open a document.

## Timeline

The timeline lists the edits you made, and can replay each of them. It helps you remember what you were working on.

### Open it

Press **Timeline**, in the **View** tab (`Ctrl+]`). The same hides it.

To stop recording, open the preferences (`Alt+Shift+P`), go to the **Timeline** page and untick **Enable Timeline**.

![The timeline panel on the right side of the window](images/timeline-panel.png)

The newest entry is at the top. Edits made one after another on the same node are grouped, and you can click a group to open it. Undo and redo steps are listed too.

When you do the same thing five times or more in a row, it is listed as one entry. For example, 20 new lines are listed as `Newline × 20`. Each word you type has its own entry.

### Replay a change

Click an entry in the list or in a group. An entry with several steps is replayed as one change. The program opens the node and switches between the content before and after the change a few times, with the changed part highlighted. Then the node goes back to how it is now. The document is not changed.

![A replay of the last box being added to a drawing](images/timeline-replay.gif)

To stop a replay, select another node.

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

{: .warning }
The timeline file is not encrypted, and it contains text you typed. It does not contain text from [password-protected areas](password-protection.md#protected-areas-in-the-timeline): changes there are listed only as **Protected**.
