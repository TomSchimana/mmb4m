# A tree that grows by itself

Draw a tree with a `SUB` that calls itself, and a different one at each press of a key.

A branch is a line with two smaller branches at its end. That one sentence is the whole program.

![A tree with a brown trunk that splits again and again, and light green twigs at the ends](images/example-tree.webp)

## Try it

1. Save the program below as `tree.bas`.
2. Start it with `mmbasic tree.bas`.
3. **Space** grows another tree, **Esc** ends the program.

## How it works

**The turtle** is a pen you steer. `FORWARD` draws, `LEFT` and `RIGHT` turn it. See [Turtle and 3D](turtle-and-3d.md).

**`PUSH` and `POP`** remember a place and come back to it. The left branch is drawn with everything on it, then the turtle returns to the fork and draws the right one:

```text
TURTLE PUSH
TURTLE LEFT turn
Branch length * 0.75, depth - 1
TURTLE PEN UP : TURTLE POP
```

The pen is lifted for the way back, because `POP` would draw a line.

**A `SUB` that calls itself** needs an end. Here `depth` gets smaller each time, and at 1 no more branches follow. With 10 levels that makes this many lines:

```basic
FOR level = 0 TO 9 : INC lines, 2 ^ level : NEXT
PRINT lines
```

```text
 1023
```

**`LOCAL turn`** matters. Each call has its own angle, so that the right branch still knows it after the left one has used its own.

**Chance** makes it look grown. `RND` changes each angle and length a little, and `RANDOMIZE` gives another tree at each start.

## The whole program

```basic title="tree.bas"
' A tree drawn by the turtle. Each branch grows two smaller ones
OPTION EXPLICIT
DIM k$
RANDOMIZE
GRAPHICS WINDOW 0, 640, 480, , , "Tree"
GRAPHICS WRITE 0
DO
  TURTLE RESET                           ' clears the window too
  CLS RGB(22, 28, 52)
  BOX 0, 440, 640, 40, 0, , RGB(20, 60, 40)
  TURTLE PEN UP
  TURTLE MOVE 320, 445
  TURTLE HEADING 0
  Branch 95, 10
  TEXT 320, 462, "Space grows another one, Esc ends", "CM", 1, 1, RGB(WHITE), -1
  DO : k$ = INKEY$ : PAUSE 20 : LOOP UNTIL k$ <> ""
LOOP UNTIL k$ = CHR$(27)

SUB Branch(length, depth)
  LOCAL turn = 18 + RND * 14
  TURTLE PEN WIDTH MAX(1, depth - 2)
  TURTLE PEN COLOUR CHOICE(depth > 3, RGB(150, 100, 60), RGB(70 + RND * 60, 190, 90))
  TURTLE PEN DOWN
  TURTLE FORWARD length
  IF depth > 1 THEN
    TURTLE PUSH
    TURTLE LEFT turn
    Branch length * (0.68 + RND * 0.14), depth - 1
    TURTLE PEN UP : TURTLE POP
    TURTLE PUSH
    TURTLE RIGHT turn
    Branch length * (0.68 + RND * 0.14), depth - 1
    TURTLE PEN UP : TURTLE POP
  ENDIF
END SUB
```

## Make it yours

- **A fir.** Turn by 60 degrees, make the side branches 0.4 as long, and let a third branch of 0.85 go straight on.
- **Autumn.** Swap the greens in `CHOICE` for `RGB(220, 90 + RND * 90, 30)`.
- **Wind.** Add 6 to the angle on one side and take 6 away on the other.
