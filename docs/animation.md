# Animation

Make things move smoothly, at the same speed on every computer.

```basic
CONST W = 640, H = 360, SPEED = 260
GRAPHICS WINDOW 0, W, H, , , "Animation"
GRAPHICS BUFFER 1, W, H
GRAPHICS WRITE 1
x = 100 : y = 80 : dx = 1 : dy = 1
TIMER = 0
DO
  seconds = TIMER / 1000 : TIMER = 0
  INC x, dx * SPEED * seconds
  INC y, dy * SPEED * seconds
  IF x < 20 OR x > W - 20 THEN dx = -dx : x = MIN(MAX(x, 20), W - 20)
  IF y < 20 OR y > H - 20 THEN dy = -dy : y = MIN(MAX(y, 20), H - 20)
  CLS RGB(15, 25, 50)
  CIRCLE x, y, 20, 1, 1, RGB(YELLOW), RGB(YELLOW)
  GRAPHICS COPY 1 TO 0
  PAUSE 10
LOOP UNTIL INKEY$ <> ""
```

[![A yellow ball in a dark blue window](images/animation.webp)](https://schimana.net/media/recordings/mmbasic-animation.mp4)

Three things in it make the difference.

## Draw into a buffer

The picture is made in buffer 1, where nobody sees it half done. `GRAPHICS COPY 1 TO 0` shows it finished. Drawn straight into the window the ball would flicker, because you would see the moment after `CLS`.

## Move by time

`TIMER` says how long the last picture took. Speed times that time is the way to go, so the ball needs the same time across the window on a slow and a fast computer. A fixed step for each round would run faster on the faster one.

## Give the computer a rest

`PAUSE 10` limits the program to about 100 pictures a second. Without it the loop takes a whole processor core for pictures no screen can show.

## Which way is best

| You have | Use |
| --- | --- |
| a picture that is new each time | a buffer, as above |
| a few figures over a fixed background | [sprites](sprites.md) |
| a world larger than the window | a [tile map](tile-maps.md) |
| a solid body that turns | [`DRAW3D`](turtle-and-3d.md) |

## When it stutters

Look for work that is the same in every round, and do it once before the loop. `OPTION COMPILE ON` helps when the program calculates much. [Faster programs](faster-programs.md) has more.
