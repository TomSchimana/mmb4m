# Sprites

Move figures over a background without wiping it out, and notice when they touch.

```basic
GRAPHICS WINDOW 0, 640, 320
GRAPHICS WRITE 0

' draw a ship once and keep it as sprite 1
CLS
TRIANGLE 0, 0, 0, 30, 45, 15, RGB(WHITE), RGB(RED)
SPRITE READ #1, 0, 0, 46, 31

' a background of stars
CLS RGB(0, 0, 40)
FOR i = 1 TO 150
  PIXEL RND * 639, RND * 319, RGB(WHITE)
NEXT

FOR x = 0 TO 560 STEP 2
  SPRITE SHOW #1, x, 145, 1
  PAUSE 10
NEXT
```

[![A red ship flies in front of small white stars](images/sprites.webp)](https://schimana.net/media/recordings/mmbasic-sprites.mp4)

`SPRITE READ` takes an area of the window as sprite 1. **Black** is transparent, so the stars show around the ship. `SPRITE SHOW` puts it at a place, and at the next `SHOW` the background is there again.

## Make one

| Command | Where the picture comes from |
| --- | --- |
| `SPRITE READ #1, x, y, w, h` | what you have drawn |
| `SPRITE LOADPNG #1, "ship.png"` | a PNG file |
| `SPRITE LOADBMP #1, "ship.bmp"` | a BMP file |
| `SPRITE LOADARRAY #1, w, h, a()` | colours in an array |
| `SPRITE LOAD "game.spr"` | a sprite file for the PicoMite or the Colour Maximite 2 |

`SPRITE COPY #1, #2, 9` makes nine more with the same picture. That is the way to many enemies of one kind.

> [!WARNING]
> Windows, buffers and sprites share their numbers. A program with `GRAPHICS BUFFER 1` begins its sprites at `#2`.

## Move many together

`SPRITE NEXT #1, x, y` only notes where a sprite goes. `SPRITE MOVE` then moves all of them at once, which looks calmer and is faster than one after the other.

The third number of `SPRITE SHOW` is the layer. Sprites collide only with those on the same layer, and with those on layer 0. A fourth number turns the picture: 1 mirrors left and right, 2 up and down, 3 both.

## Notice a collision

```basic
GRAPHICS WINDOW 0, 200, 60
GRAPHICS WRITE 0
BOX 0, 0, 20, 20, 0, , RGB(RED)
SPRITE READ #1, 0, 0, 20, 20
SPRITE COPY #1, #2, 1
CLS
SPRITE SHOW #2, 150, 20, 1
SPRITE INTERRUPT Hit
FOR x = 0 TO 170 STEP 2
  SPRITE SHOW #1, x, 20, 1
  IF done THEN EXIT FOR
NEXT
PRINT "Stopped at"; x

SUB Hit
  done = 1
END SUB
```

```text
Stopped at 130
```

`SPRITE INTERRUPT` names the `SUB` that runs when sprites touch or reach the edge. `SPRITE(S)` tells which one it was, and `SPRITE(C, 1)` how many sprites touch sprite 1.

## Before you draw on the background

A sprite remembers what is behind it. If you draw there while it is shown, it brings the old picture back. Hide them first:

1. `SPRITE HIDE ALL`
2. Draw.
3. `SPRITE RESTORE`

`SPRITE CLOSE ALL` removes every sprite. Sprites have the numbers **1 to 255**.
