# Draw shapes

Draw lines, boxes, circles and curves, each of them with a single command.

```basic
GRAPHICS WINDOW 0, 640, 300
GRAPHICS WRITE 0
CLS RGB(16, 20, 40)
LINE AA 30, 30, 130, 120, 3, RGB(YELLOW)
BOX 170, 30, 110, 90, 3, RGB(WHITE), RGB(BLUE)
RBOX 320, 30, 110, 90, 20, RGB(WHITE), RGB(0, 140, 70)
CIRCLE 540, 75, 45, 3, 1, RGB(WHITE), RGB(RED)
TRIANGLE 30, 260, 130, 260, 80, 170, RGB(WHITE), RGB(255, 140, 0)
ARC 225, 215, 30, 48, 0, 240, RGB(MAGENTA)
DIM x%(4) = (340, 420, 410, 350, 320), y%(4) = (170, 185, 255, 260, 215)
POLYGON 5, x%(), y%(), RGB(WHITE), RGB(128, 60, 200)
DIM bx%(3) = (480, 500, 580, 610), by%(3) = (260, 120, 320, 170)
BEZIER bx%(), by%(), 4, RGB(CYAN)
```

![Eight shapes on a dark ground: a line, a box, a rounded box, a disc, a triangle, an open ring, a five-sided figure and a curve](images/drawing.webp)

| Command | What the numbers mean |
| --- | --- |
| `LINE x1, y1, x2, y2, width, colour` | from one point to the other. A width below 0, such as `-5`, lies on both sides of the line |
| `LINE AA x1, y1, x2, y2, width, colour` | the same with smooth edges, for slanted lines. Near level or upright it gets thinner, there use `LINE` |
| `BOX x, y, w, h, border, colour, fill` | top left corner and size |
| `RBOX x, y, w, h, radius, colour, fill` | the same with round corners |
| `CIRCLE x, y, r, border, aspect, colour, fill` | centre and radius, an aspect of 2 is twice as wide |
| `TRIANGLE x1, y1, x2, y2, x3, y3, colour, fill` | three corners |
| `ARC x, y, r1, r2, from, to, colour` | a ring between two angles, 0 is at the top |
| `POLYGON n, x%(), y%(), colour, fill` | as many corners as you like |
| `BEZIER x%(), y%(), n, colour` | a curve pulled by its points |
| `PIXEL x, y, colour` | one point |

Leave the fill out and a shape is hollow. A fill of `-1` says the same.

## Colours

`RGB(red, green, blue)` mixes a colour from three values of 0 to 255. These have names:

`RGB(BLACK)`, `BLUE`, `GREEN`, `CYAN`, `RED`, `MAGENTA`, `YELLOW`, `WHITE`, `GRAY`, `ORANGE`, `BROWN`, `PINK`, `GOLD` and more.

`COLOUR RGB(YELLOW), RGB(BLUE)` sets the drawing and the background colour for commands that name none. `CLS` clears with the background colour, `CLS RGB(BLUE)` with another.

`PIXEL(x, y)` as a function reads a colour back.

## Fill an area

`FILL` pours colour into an area until it meets another colour:

```basic
GRAPHICS WINDOW 0, 320, 200
GRAPHICS WRITE 0
CIRCLE 130, 100, 60
CIRCLE 190, 100, 60
FILL 160, 100, RGB(YELLOW)
FILL 100, 100, RGB(BLUE)
FILL 220, 100, RGB(RED)
```

![Two circles that overlap. The left part is blue, the middle yellow, the right part red](images/drawing-fill.webp)

## Draw many at once

Most commands take arrays in place of numbers and then draw one shape for each element. That is much faster than a loop:

```basic
OPTION BASE 0
GRAPHICS WINDOW 0, 640, 200
GRAPHICS WRITE 0
DIM INTEGER x(39), y(39), w(39), h(39), c(39)
FOR i = 0 TO 39
  h(i) = 90 + 80 * SIN(i / 4)
  x(i) = i * 16 : y(i) = 200 - h(i) : w(i) = 13
  c(i) = RGB(60 + i * 4, 120, 255 - i * 5)
NEXT
BOX x(), y(), w(), h(), 0, , c()
```

![Forty bars side by side, whose tops form a wave. Their colour goes from blue to red](images/drawing-many.webp)
