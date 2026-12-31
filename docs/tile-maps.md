# Tile maps

Build a world that is larger than the window out of small pictures, and scroll through it.

```basic
' four tiles of 16 by 16 in one picture: grass, water, road, tree
GRAPHICS BUFFER 1, 64, 16
GRAPHICS WRITE 1
BOX 0, 0, 16, 16, 0, , RGB(0, 128, 0)
BOX 16, 0, 16, 16, 0, , RGB(0, 128, 255)
LINE 19, 6, 27, 6, 1, RGB(0, 255, 255)
BOX 32, 0, 16, 16, 1, RGB(255, 64, 0), RGB(255, 128, 0)
BOX 48, 0, 16, 16, 0, , RGB(0, 128, 0)
CIRCLE 56, 7, 6, 1, 1, RGB(0, 64, 0), RGB(0, 64, 0)
SAVE IMAGE "tiles.bmp"
FLASH LOAD IMAGE 1, "tiles.bmp", O

GRAPHICS WINDOW 0, 160, 96, , , "World", 3
GRAPHICS WRITE 0
TILEMAP CREATE world, 1, 1, 16, 16, 4, 12, 6
FOR x = 0 TO 32
  TILEMAP DRAW 1, 0, x, 0, 0, 0, 160, 96
  PAUSE 20
NEXT
END

world:
DATA 1,1,4,1,2,2,1,1,4,1,1,1
DATA 1,4,1,1,2,2,1,1,1,1,4,1
DATA 3,3,3,3,3,3,3,3,3,3,3,3
DATA 1,1,1,2,2,1,1,4,1,1,1,1
DATA 4,1,1,2,2,1,1,1,1,4,1,1
DATA 1,1,2,2,1,4,1,1,1,1,1,4
```

![A small world seen from above: an orange road, a blue river and dark green trees on grass](images/tile-maps.webp)

## How it works

1. The tiles stand side by side in one picture. They are counted from 1, and 0 is an empty place.
2. `FLASH LOAD IMAGE 1` keeps that picture in slot 1. The `O` lets it replace an older one. A slot holds the **16 colours** of the PicoMite, so other colours become the nearest of them.
3. `TILEMAP CREATE world, 1, 1, 16, 16, 4, 12, 6` makes map 1 from slot 1. A tile is 16 by 16, **4** stand in a row of the picture, and the map has 12 columns and 6 rows.
4. `TILEMAP DRAW 1, 0, x, 0, 0, 0, 160, 96` draws the part of the world that begins at `x, 0` into window 0.

Only what fits the window is drawn, so a huge world costs no more time than a small one.

## Change and ask

| Write | For |
| --- | --- |
| `TILEMAP SET 1, 3, 2, 4` | tile 4 at column 3, row 2, both counted from 0, such as a door that opens |
| `TILEMAP(TILE 1, x, y)` | which tile is at a place in the world |
| `TILEMAP ATTR kinds, 1, 4` | reads a number for each kind of tile, such as 1 for solid |
| `TILEMAP(COLLISION 1, x, y, w, h, 1)` | the first tile under a figure whose number from `ATTR` has a 1, or 0 |
| `TILEMAP SCROLL 1, 2, 0` | moves the stored view by two pixels. `TILEMAP(VIEWX 1)` and `VIEWY` give its place to `TILEMAP DRAW` |

`TILEMAP LOAD` reads the map from a text file, for worlds too large for `DATA`. Up to four maps can lie over each other, so a far background can move slower than a near one.

A figure on the map is a [sprite](sprites.md), or a tile that moves, with `TILEMAP SPRITE CREATE`. The tile map manual of the PicoMite in the [PDF folder](https://github.com/UKTailwind/PicoMite/tree/main/PDF) describes every part.
