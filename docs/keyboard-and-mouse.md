# Keyboard and mouse

Ask for a line, react to a single key, and follow the mouse in a window.

![A painting program: colours, a slider and a button above a picture made with the mouse](images/example-paint.webp)

```basic
INPUT "Your name"; name$
PRINT "Hello " + name$
```

`INPUT` waits for a line and Enter. For text with commas in it use `LINE INPUT "Text: ", t$`, because `INPUT` splits at a comma.

## One key without Enter

`INKEY$` gives the key that was pressed, or an empty text when there was none:

```basic
PRINT "Press keys, Esc ends."
DO
  k$ = INKEY$
  IF k$ <> "" THEN PRINT ASC(k$)
  PAUSE 10
LOOP UNTIL k$ = CHR$(27)
```

Letters come as themselves, and the other keys have numbers:

| Key | Number | Key | Number |
| --- | --- | --- | --- |
| Up | 128 | Home | 134 |
| Down | 129 | End | 135 |
| Left | 130 | Page up | 136 |
| Right | 131 | Page down | 137 |
| Insert | 132 | F1 to F12 | 145 to 156 |
| Delete | 127 | Esc | 27 |
| Enter | 10 | Tab | 9 |

It works in the terminal and in a window, whichever is in front.

## Keys that are held

A game wants to know what is held **now**, also two keys at once. That is `KEYDOWN`, and it needs a window:

```basic
GRAPHICS WINDOW 0, 320, 240, , , "Arrow keys move"
GRAPHICS WRITE 0
x = 160 : y = 120
DO
  FOR i = 1 TO KEYDOWN(0)
    SELECT CASE KEYDOWN(i)
      CASE 128 : INC y, -2
      CASE 129 : INC y, 2
      CASE 130 : INC x, -2
      CASE 131 : INC x, 2
    END SELECT
  NEXT
  CLS
  CIRCLE x, y, 10, 1, 1, RGB(YELLOW), RGB(YELLOW)
  PAUSE 16
LOOP UNTIL INKEY$ = CHR$(27)
```

`KEYDOWN(0)` says how many keys are held, `KEYDOWN(1)` is the first of them. `KEYDOWN(7)` adds up 1 for Alt, 2 for Ctrl and 8 for Shift on the left, and 16, 32 and 128 on the right.

## A key as an interrupt

`ON KEY 27, Leave` runs the `SUB` `Leave` when Esc is pressed, wherever the program is. In the terminal the arrow keys and the F keys set it off too, because they begin with the same character. `ON KEY Any` does it for every key.

`Ctrl-C` stops a program. After `OPTION BREAK 0` it does not, and the program gets the key as 3.

## The mouse

```basic
GRAPHICS WINDOW 0, 640, 480, , , "Paint"
GRAPHICS WRITE 0
DO
  IF MOUSE(L) THEN CIRCLE MOUSE(X), MOUSE(Y), 4, 1, 1, RGB(CYAN), RGB(CYAN)
  IF MOUSE(R) THEN CLS
  PAUSE 5
LOOP UNTIL INKEY$ <> ""
```

| Function | What it gives |
| --- | --- |
| `MOUSE(X)`, `MOUSE(Y)` | the place in the window |
| `MOUSE(L)`, `MOUSE(R)`, `MOUSE(W)` | 1 while the left, right or middle button is held |
| `MOUSE(D)` | 1 after a double click |
| `MOUSE(S)` | the steps of the wheel since the start, added up |

Ready-made buttons and sliders are [controls](window-controls.md). Game pads are on [Controllers](controllers.md).
