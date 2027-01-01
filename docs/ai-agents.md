---
title: AI agents
nav_order: 12
---

# AI agents

An AI agent, such as Claude Code, can read and edit the document that is open in Morello while you watch. This is off until you turn it on. On Windows it needs Windows 10 version 1803 or later.

You can ask an agent to:

- find notes about a topic, even when they use other words;
- sort, move and group nodes;
- make a new page from your notes, a web page or a document;
- tidy a page: headings, tables, code and colours;
- summarise a page or a whole branch;
- draw a simple diagram.

{: .note }
What the agent reads is sent to the company that runs its AI model. Check its privacy terms first, and hide the notes you want to keep out of reach.

## Turn it on

1. Choose **File > Tools > Allow/Deny AI Agent Access**.
2. A window shows how to connect each agent, with a **Copy** button. Do this once for each agent you use.

| Agent | How to connect it |
|:--|:--|
| Claude Code | Run the command in a terminal. It starts with `claude mcp add morello` |
| Codex CLI | Run the command in a terminal. It starts with `codex mcp add morello` |
| Gemini CLI | Add the text to `~/.gemini/settings.json`, under `mcpServers` |
| GitHub Copilot | Add the text to `~/.copilot/mcp-config.json`, under `mcpServers` |

![The window with the command for each agent](images/agent-connect.png)

Other agents that support MCP (Model Context Protocol) can use the same command.

Then start the agent and ask for something, for example: *"In Morello, make a page that summarises the Projects branch."*

The program remembers the setting. Choose the same menu item to turn access off.

## What an agent can do

An agent can list, read and search nodes; add, move, change and delete them; edit and format text; and work with tables, code, images, formulas, attached files and drawings.

It cannot run code, export, save, change your preferences or unlock protected areas through Morello. An agent can have other tools of its own that do such things.

## Stay in control

**One document.** An agent stays with the document that it used first, also when you go to the window of another one. To let it work on the other document, ask it to switch.

**While you work.** You can read and write while an agent works: your page, your cursor and your selection stay where they are. While a menu or a window of Morello is open, or you are drawing a line, an agent can read but not change anything. The window with the commands to connect an agent is the exception: you can leave it open while you try the connection.

**Undo.** Each change is one undo step with a name that starts with "Agent:". Press `Ctrl+Z` to undo it. If the [timeline](undo-and-timeline.md#timeline) is on, the changes are listed there too.

**Questions before deleting.** The program asks you before an agent deletes nodes, objects, drawings, table rows or columns, or a large amount of text. This includes the pictures and files in the cells of a table, and a picture that is replaced with another one. The window shows what would be lost.

![The question shown when an agent wants to delete a node](images/agent-delete.png)

**Allow Deletions for 10 Minutes** stops the questions for that time. To turn them off completely, untick **Ask Before AI Agents Delete** in **Preferences > General**.

**Hidden nodes.** To hide a node from agents, open its properties (`F2`) and tick **Hide from AI Agents** below **This Node** or **The Subnodes**.

![Node properties, with Hide from AI Agents in the middle](images/node-properties.png)

**Nodes an agent cannot change.** Read-only nodes and locked [password-protected areas](password-protection.md) are refused.

**Backup.** Before the first change by an agent in a session, the program copies the saved document to a file ending in `.agent-backup`, next to its backups.

**Only on your computer.** The agent connects through a local socket that only your user account can use. It is not open to the network.
