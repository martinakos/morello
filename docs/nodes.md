---
title: Nodes and the tree
nav_order: 3
---

# Nodes and the tree

Your notes are nodes in a tree. A node can have subnodes, and they can have subnodes too.

![The Tree tab](images/tree-tab.png)

## Add and change nodes

| To do this | Use |
|:--|:--|
| Add a node at the same level | **Tree > Add Node** (`Ctrl+N`) |
| Add a node inside the selected one | **Tree > Add Subnode** (`Ctrl+Shift+N`) |
| Make a copy of a node | **Tree > Duplicate** (`Ctrl+Shift+D`). Its arrow also copies the subnodes |
| Copy a node to another document | **Copy Node and Subnodes** in one window, **Paste Node and Subnodes** in the other |
| Change the name, icon, colour or tags | **Tree > Properties** (`F2`) |
| Protect a node from changes | **Tree > Read Only** (`Alt+Shift+R`). The tree shows a lock |
| Delete a node and its subnodes | **Tree > Delete** |

All of this can be [undone](undo-and-timeline.md). The same commands are in the menu that opens when you right-click a node:

![The menu of a node](images/node-menu.png)

## Move and sort nodes

Drag a node to another place in the tree. You can also use **Move** and **Sort** in the **Tree** tab:

![The Move menu](images/move-menu.png)

- **Node Up** and **Node Down** change the order. **Node Left** moves the node out of its parent, and **Node Right** moves it into the node above.
- **Node Change Parent** lets you choose the new parent from the tree, which is easier than dragging in a long tree.
- **Sort Siblings** sorts the nodes at the same level as the selected one. **Sort Tree** sorts all the nodes.

If you often move nodes to the same place, such as an "Archive" node, you can [make a command for it](preferences.md#move-nodes-to-a-favourite-place).

## Open and close branches

The two small buttons above the tree open all the nodes (`Ctrl+Shift+E`) and close them (`Ctrl+Shift+Y`). To open or close one node with everything below it, click it with the middle button of the mouse.

`Alt+Left` and `Alt+Right` go back and forward between the nodes you visited.

## Find a node by its name

Type a part of the name in the **Find a node** field above the tree. `Ctrl+Shift+G` puts the cursor there, and so does a letter typed in the tree.

![The tree shows only the node with "pie" in its name, and its parent](images/find-node.png)

The tree then shows only the nodes that match, and their parents. `Up` and `Down` choose a node, `Enter` opens it, and `Esc` shows the whole tree again.

To search in the text of the pages, see [Search and replace](search.md).

## Node properties

Press `F2` or **Properties**:

![The Node Properties window](images/node-properties.png)

- The button on the left of the name sets the **icon**.
- **B**, *I*, U, S and **Color** change how the name looks in the tree.
- **Exclude from Searches** leaves the node out of [searches](search.md).
- **Hide from AI Agents** keeps the node out of reach of [AI agents](ai-agents.md).
- **Read Only** prevents changes to the page.
- **Wrap Lines** makes long lines continue in the next line. It is the same as [**Wrap**](text.md#alignment-and-wrapping) in the **Home** tab.

The last lines show the ID of the node, its size, and how many of its images have been [read](text-in-images.md).

The dates when the node was created and modified are at the right end of the **Tree** tab.

## Tags

Tags are words that you give to a node in its properties, such as `house` or `travel`. Type a tag and press `Enter`, or choose one that you have already used with the arrow at the end of the field.

**Tags**, in the **Tree** tab, shows all the tags of the document. Choose one to see its nodes, and click a node to go to it.

![The Browse Tags window, with the nodes that have the tag "house"](images/tags.png)
