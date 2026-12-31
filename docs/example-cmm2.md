# A flight through the stars

Write a program for a Colour Maximite 2, and run it on your computer first.

400 stars come towards you. It is an old trick and a good one to learn how pages work, because everything is drawn anew many times a second.

[![Many small stars in white and blue on black, larger ones near the edge](images/example-cmm2.webp)](https://schimana.net/media/recordings/mmbasic-example-cmm2.mp4)

## Try it

1. Save the program below as `stars.bas`.
2. Start it as that machine:

   ```sh
   mmbasic -s CMM2 stars.bas
   ```

3. Any key ends the flight. On the machine itself `RUN "stars.bas"` does the same.

## How it works

**Depth is a division.** A star has a place `x`, `y` and a distance `z`. On the screen it stands at x divided by z. As z gets smaller the star moves outwards, slowly at first and then quickly:

```basic
FOR z = 100 TO 20 STEP -20
  PRINT z, 400 + CINT(8000 / z)
NEXT
```

```text
 100	 480
 80	 500
 60	 533
 40	 600
 20	 800
```

**Two pages.** `PAGE WRITE 1` draws where nobody sees it. `PAGE COPY 1 TO 0, B` shows the finished picture and waits for the moment between two pictures of the screen.

**Near is bright.** The colour follows from the distance as well, and near stars are a pixel larger.

**No star is ever lost.** One that leaves the screen begins again far away.

`MM.HRES` and `MM.VRES` give the size, so the program runs in every `MODE`.

## The whole program

```basic title="stars.bas"
' A flight through the stars for a Colour Maximite 2: mmbasic -s CMM2 stars.bas
OPTION EXPLICIT
OPTION BASE 0
CONST N = 399
DIM FLOAT x(N), y(N), z(N), px, py
DIM INTEGER i, bright

MODE 1, 8
PAGE WRITE 1
FOR i = 0 TO N : NewStar i : z(i) = RND * 100 + 1 : NEXT
DO
  CLS
  FOR i = 0 TO N
    z(i) = z(i) - 0.8
    IF z(i) < 1 THEN NewStar i
    px = MM.HRES / 2 + x(i) / z(i)
    py = MM.VRES / 2 + y(i) / z(i)
    IF px < 0 OR py < 0 OR px >= MM.HRES OR py >= MM.VRES THEN
      NewStar i
    ELSE
      bright = 255 - z(i) * 2
      CIRCLE px, py, CHOICE(z(i) < 30, 2, 1), 0, 1, , RGB(bright, bright, 255)
    ENDIF
  NEXT
  TEXT MM.HRES / 2, MM.VRES - 20, "Any key ends the flight", "CM", 1, 1, RGB(CYAN), -1
  PAGE COPY 1 TO 0, B
LOOP UNTIL INKEY$ <> ""

SUB NewStar(k)
  x(k) = (RND - 0.5) * 40000
  y(k) = (RND - 0.5) * 30000
  z(k) = 100
END SUB
```

## Make it yours

- **Faster.** Take 2 away from `z(i)` and not 0.8.
- **A turn.** Add a little to `x(i)` for all stars while an arrow key is held.
- **For a PicoMite.** `MODE 2`, and `FRAMEBUFFER` in place of the pages, see [PicoMite programs](picomite.md).
