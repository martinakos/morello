---
title: Drawing canvases
nav_order: 7
---

# Drawing canvases

A drawing canvas floats over the page. Use one to draw a diagram, or to mark up the text and images below it. A page can have several canvases.

![A canvas with three boxes joined by arrows, and the drawing toolbar below it](images/canvas-editing.png)

## Add a canvas

1. Press **Drawing** in the **Insert** tab (`Alt+Shift+W`). The pointer becomes a cross.
2. Drag on an empty place of the page to set the position and the size.

## Canvas editing mode

Canvases can only be changed in canvas editing mode. The **Drawing** button turns it on. The status bar then shows **Canvas Editing** in red.

Click a canvas to work on it. Its toolbar appears.

- To **move** the canvas, drag the bar at its top.
- To **resize** it, drag an edge or a corner.
- To **leave** the mode, press `Esc`, or click on the page outside every canvas. `Esc` also cancels what you are dragging or drawing.

## Drawing tools

From left to right, the toolbar has:

| Button | What it does |
|:--|:--|
| Select | Select, move and change things you have drawn |
| Lines | Pencil, line, polyline and Bezier curve |
| Shapes | Rectangle, rounded rectangle, ellipse, triangle, diamond, arrow and double arrow |
| Text | Click to place a text |
| Rotate and scale | Turn or resize the selected items |
| Line width, arrow heads, line style | The look of lines and outlines |
| Two colours | The left one is for lines, the right one for the fill |
| Opacity | How see-through the item is |
| Fill | Turns the fill of shapes on or off |
| Canvas properties | See [below](#canvas-properties) |
| Delete | Deletes the whole canvas, after asking |

The buttons for lines, shapes, and rotate and scale open a menu:

![The menu with pencil, line, polyline and Bezier curve](images/canvas-menu-1.png)

![The menu with the shapes](images/canvas-menu-2.png)

![The menu with rotate and scale](images/canvas-menu-3.png)

- **Polyline:** click once for each point, and double-click to finish. `Ctrl+Z`, a right-click or a click on another canvas cancels a polyline or a curve that is not finished.
- **Bezier curve:** when the curve is finished, select it and drag its round handles to change its shape.
- **Text:** double-click a text with the Text tool to change it.

## Change what you have drawn

Choose the **Select** tool and click an item. To select several, hold `Ctrl` and click them, or drag a box around them.

- Drag the selection to move it.
- Change the colour, line or opacity in the toolbar to apply it to the whole selection.
- `Delete` removes it, and `Ctrl+X`, `Ctrl+C` and `Ctrl+V` cut, copy and paste.

Every change can be undone with `Ctrl+Z`.

## Canvas properties

In canvas editing mode, right-click the canvas and choose **Canvas Properties**, or press the button in the toolbar. You can set the name, the background colour and opacity, how round the corners are, and whether the border shows when you are not editing.

![The Canvas Properties window](images/canvas-properties.png)

## Copy a canvas

In canvas editing mode, right-click the canvas to cut, copy or paste it. You can paste it on another page. `Ctrl+V` also pastes a copied canvas outside canvas editing mode.

## Search and export

Search looks at the names of canvases and the text in them. This is the **Drawing Canvases** box in the **Filters** of the search window, ticked by default. PDF and HTML export include the canvases.
