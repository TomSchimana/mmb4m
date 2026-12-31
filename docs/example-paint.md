# Paint with the mouse

Make a small painting program with colours, a slider for the brush and a button.

You choose a colour at the top, hold the mouse button and draw. **S** saves the picture as a PNG file.

![A painting of a red flower with an orange stem, a sun and a green hill. Above it are eight colours, a slider and a button](images/example-paint.webp)

## Try it

1. Save the program below as `paint.bas`.
2. Start it with `mmbasic paint.bas`.
3. Click a colour and draw. **S** saves `painting.png`, **Esc** leaves.

## How it works

**The mouse** is asked in every round. `MOUSE(X)` and `MOUSE(Y)` are its place, `MOUSE(L)` is 1 while the left button is held.

**No gaps.** A quick hand moves many pixels between two rounds. So the program remembers the last place and sets one disc beside the other from there to the new one.

**The colours** are boxes the program draws itself. Which one was clicked follows from x, because a new one begins every 40 pixels:

```basic
x = 137
PRINT "Colour number"; (x - 10) \ 40
```

```text
Colour number 3
```

**Slider and button** come ready-made. `CTRLVAL(#1)` is the size of the brush. `GUI INTERRUPT` calls `Pressed` when the button was clicked, and `CLICK(REF)` is its number.

**Save a part.** `SAVE PNG` takes a place and a size, so the bar at the top is not in the picture.

## The whole program

```basic title="paint.bas"
' Paint with the mouse: colours and a slider at the top, S saves
OPTION EXPLICIT
CONST W = 640, H = 480, BAR = 56
DIM INTEGER i, n, colour, x, y, oldx, oldy, down
DIM INTEGER c(7) = (RGB(WHITE), RGB(RED), RGB(ORANGE), RGB(YELLOW), RGB(GREEN), RGB(CYAN), RGB(BLUE), RGB(BLACK))
DIM k$

GRAPHICS WINDOW 0, W, H, , , "Paint"
GRAPHICS WRITE 0
CLS RGB(BLACK)
BOX 0, 0, W, BAR, 0, , RGB(50, 54, 70)
FOR i = 0 TO 7
  BOX 10 + i * 40, 12, 32, 32, 1, RGB(WHITE), c(i)
NEXT
GUI SLIDER #1, 350, 14, 180, 28, RGB(CYAN), RGB(BLACK), 1, 20
GUI BUTTON #2, "Clear", 550, 12, 80, 32, RGB(WHITE), RGB(RED)
GUI INTERRUPT Pressed
CTRLVAL(#1) = 5
colour = c(3)

DO
  x = MOUSE(X) : y = MOUSE(Y)
  IF MOUSE(L) = 0 THEN
    down = 0
  ELSEIF y > BAR + CTRLVAL(#1) THEN
    IF down = 0 THEN oldx = x : oldy = y
    n = MAX(ABS(x - oldx), ABS(y - oldy), 1)
    FOR i = 0 TO n                         ' one disc beside the other
      CIRCLE oldx + (x - oldx) * i / n, oldy + (y - oldy) * i / n, CTRLVAL(#1), 1, 1, colour, colour
    NEXT
    down = 1
  ELSEIF x > 10 AND x < 330 AND y < BAR THEN
    down = 0
    colour = c((x - 10) \ 40)
    BOX 0, BAR - 4, W, 4, 0, , colour
  ENDIF
  oldx = x : oldy = y
  k$ = UCASE$(INKEY$)
  IF k$ = "S" THEN SAVE PNG "painting.png", 0, BAR, W, H - BAR
  PAUSE 5
LOOP UNTIL k$ = CHR$(27)

SUB Pressed
  IF CLICK(REF) = 2 THEN BOX 0, BAR, W, H - BAR, 0, , RGB(BLACK)
END SUB
```

## Make it yours

- **More colours.** Fill `c()` with other values of `RGB(red, green, blue)`.
- **A rubber.** Black is one already. `MOUSE(R)` for the right button could always draw in black.
- **Fill.** On the key **F**, `FILL x, y, colour` fills the area under the mouse.
