# Turtle and 3D

Draw patterns by telling a pen where to go, and turn solid bodies in space.

```basic
GRAPHICS WINDOW 0, 640, 480
GRAPHICS WRITE 0
TURTLE RESET
TURTLE PEN UP
TURTLE MOVE 320, 240
TURTLE PEN DOWN
FOR i = 1 TO 180
  TURTLE PEN COLOUR RGB(75 + i, 255 - i, 200)
  TURTLE FORWARD i * 2.3
  TURTLE RIGHT 121
NEXT
```

![A spiral of triangles, each a little larger and turned, from green in the middle to pink outside](images/turtle.webp)

The turtle starts in the middle and looks up. `FORWARD` draws a line, `RIGHT` and `LEFT` turn it by degrees.

| Command | What it does |
| --- | --- |
| `TURTLE PEN UP`, `PEN DOWN` | moves without or with drawing |
| `TURTLE PEN WIDTH 3` | a thicker line |
| `TURTLE MOVE x, y` | goes to a place, and draws a line there unless the pen is up |
| `TURTLE HEADING 90` | looks to the right |
| `TURTLE BEGIN_FILL`, `END_FILL` | fills what lies between |
| `TURTLE PUSH`, `POP` | remembers the place and comes back to it |

`PUSH` and `POP` make trees: draw a branch, come back, draw the next.

## Turn a body

```basic
OPTION BASE 0
GRAPHICS WINDOW 0, 320, 240, , , "Cube", 2
GRAPHICS BUFFER 1, 320, 240
GRAPHICS WRITE 1
DIM v(2, 7) = (-1,-1,-1, 1,-1,-1, 1,1,-1, -1,1,-1, -1,-1,1, 1,-1,1, 1,1,1, -1,1,1)
DIM INTEGER n(5) = (4,4,4,4,4,4)
DIM INTEGER f(23) = (0,1,2,3, 5,4,7,6, 4,0,3,7, 1,5,6,2, 3,2,6,7, 4,5,1,0)
DIM INTEGER c(6) = (RGB(WHITE), RGB(RED), RGB(BLUE), RGB(GREEN), RGB(YELLOW), RGB(MAGENTA), RGB(CYAN))
DIM INTEGER edge(5), fill(5) = (1,2,3,4,5,6)
DIM q(4)
MATH SCALE v(), 40, v()
DRAW3D CREATE 1, 8, 6, 1, v(), n(), f(), c(), edge(), fill()
DRAW3D CAMERA 1, 300
DO
  MATH Q_CREATE RAD(a), 1, 1, 0, q()
  DRAW3D ROTATE q(), 1
  CLS
  DRAW3D SHOW 1, 0, 0, 500
  GRAPHICS COPY 1 TO 0
  INC a, 2
  PAUSE 20
LOOP UNTIL INKEY$ <> ""
```

[![A cube with coloured faces, seen from a corner](images/cube.webp)](https://schimana.net/media/recordings/mmbasic-cube.mp4)

- `v()` holds the eight corners, each as x, y and z.
- `n()` says how many corners each face has, `f()` which ones.
- `c()` is the list of colours. `edge()` and `fill()` choose one of them for each face.
- `MATH Q_CREATE` makes a turn by an angle around an axis, here `1, 1, 0`.

What lies behind is hidden without any work of yours. `RAY` draws the view through a maze, as early 3D games did. The [manuals](manuals.md) of the PicoMite have a volume for each of the two.
