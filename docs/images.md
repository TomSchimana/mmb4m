# Pictures from files

Load a picture, cut parts out of it, and turn or resize them.

```basic
GRAPHICS WINDOW 0, 96, 64
GRAPHICS WRITE 0
CLS RGB(30, 60, 130)
CIRCLE 48, 32, 24, 1, 1, RGB(YELLOW), RGB(YELLOW)
CIRCLE 40, 26, 3, 1, 1, 0, 0
CIRCLE 56, 26, 3, 1, 1, 0, 0
ARC 48, 32, 13, 15, 110, 250, 0
SAVE PNG "smile.png"
```

This makes a small picture to work with. The next program loads it and changes it:

```basic
GRAPHICS WINDOW 0, 640, 320
GRAPHICS WRITE 0
CLS RGB(20, 20, 30)
LOAD PNG "smile.png", 20, 20
IMAGE RESIZE 20, 20, 96, 64, 150, 20, 288, 192
IMAGE ROTATE 20, 20, 96, 64, 480, 40, 30
```

![A small smiling face at the left, the same face three times as large in the middle and turned by 30 degrees at the right](images/images.webp)

## Load

| Command | For |
| --- | --- |
| `LOAD PNG "a.png", x, y, -1` | PNG. The `-1` leaves transparent parts out, without it they become black |
| `LOAD JPG "a.jpg", x, y` | photos |
| `LOAD IMAGE "a.bmp", x, y` | BMP |
| `LOAD GIF "a.gif", x, y` | GIF. An animated one moves on its own while your program runs |

The picture goes on the surface `GRAPHICS WRITE` has chosen. To keep a picture for later, load it into a [buffer](graphics.md#draw-where-nobody-sees-it).

## Change

- **Resize.** `IMAGE RESIZE x, y, w, h, x2, y2, w2, h2` draws the first area into the second.
- **Turn.** `IMAGE ROTATE x, y, w, h, x2, y2, angle` turns it by degrees. Corners that do not fit are cut off and the empty ones become black. `ROTATE_FAST` leaves them as they were.
- **Slant.** `IMAGE WARP_H` and `IMAGE WARP_V` draw it as a wall seen from the side.
- **Mirror and copy.** `BLIT x, y, x2, y2, w, h` moves an area as it is.

`RESIZE_FAST` and `ROTATE_FAST` are quicker and coarser, for pictures that move.

## One file with many pictures

Games keep all their figures in one large picture. Load it into a buffer once and copy the part you need:

```basic
GRAPHICS WINDOW 0, 320, 200
GRAPHICS BUFFER 1, 96, 64
GRAPHICS WRITE 1
LOAD PNG "smile.png"
GRAPHICS WRITE 0
FOR i = 0 TO 4
  BLIT 24, 8, 10 + i * 60, 70, 48, 48, 1
NEXT
```

![The same face five times in a row](images/images-sheet.webp)

The last number of `BLIT` is the surface it reads from. A figure that moves over a background is better made a [sprite](sprites.md).

## Save

`SAVE PNG "name.png"` saves the surface, `SAVE PNG "name.png", 10, 10, 100, 50` a part of it. `SAVE JPG` and `SAVE IMAGE` work the same way.
