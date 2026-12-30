[← Documentation](README.md)

# Graphics

There are no screen modes. A program opens a window and draws into it, and that window is a real macOS window, movable and closable.

```basic
GRAPHICS WINDOW 0, 640, 480, , , "My program"
GRAPHICS WRITE 0
CLS
CIRCLE 320, 240, 100
```

Drawing commands go to the surface `GRAPHICS WRITE` selected. Until one is selected they stop the program with `Invalid graphics write surface`.

## Three kinds of surface

A **window** is what you see. `GRAPHICS WINDOW id, width, height`, with ids from 0 to 255.

A **buffer** is off-screen. `GRAPHICS BUFFER id, width, height`. Drawing a frame into a buffer and copying it to the window when it is complete avoids flicker.

A **sprite** is a small image with transparency, made with `GRAPHICS SPRITE` or `SPRITE READ` and moved with the `SPRITE` commands.

Every drawing command works on all three, and `BLIT` moves pixels between any of them.

```basic
GRAPHICS BUFFER 1, 640, 480
GRAPHICS WRITE 1
' draw the frame
GRAPHICS COPY 1 TO 0
```

`GRAPHICS COPY src TO dst [, when] [, transparent]`. Pass `1` as the last argument, `GRAPHICS COPY 1 TO 0, , 1`, and black pixels on the source are left out. Surfaces of different sizes can be copied to each other. The source lands at the top left, clipped if it is bigger, leaving the rest untouched if it is smaller.

## Solid bodies

`DRAW3D` turns and draws bodies made of flat faces, as on the PicoMite and the Colour Maximite 2, and hides what lies behind. It works in every mode. This cube turns until a key is pressed:

```basic
OPTION BASE 0
GRAPHICS WINDOW 0, 320, 240
GRAPHICS BUFFER 1, 320, 240
GRAPHICS WRITE 1
DIM v(2, 7) = (-1,-1,-1, 1,-1,-1, 1,1,-1, -1,1,-1, -1,-1,1, 1,-1,1, 1,1,1, -1,1,1)
DIM INTEGER n(5) = (4,4,4,4,4,4)
DIM INTEGER f(23) = (0,1,2,3, 5,4,7,6, 4,0,3,7, 1,5,6,2, 3,2,6,7, 4,5,1,0)
DIM INTEGER c(1) = (RGB(WHITE), RGB(BLUE)), edge(5), fill(5) = (1,1,1,1,1,1)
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
LOOP WHILE INKEY$ = ""
```

`v` holds the corners, `n` how many each face has, `f` which ones. `edge` and `fill` say which of the colours in `c` a face has.

## Images

`LOAD IMAGE`, `LOAD PNG`, `LOAD JPG` and `LOAD GIF` draw a file on the surface. An animated GIF goes on in the background until the program ends, the next `LOAD GIF` starts, or `LOAD GIF` comes without a name. It stays on the surface it was loaded on.

`IMAGE RESIZE` and `IMAGE ROTATE` take a part of the picture and draw it larger, smaller or turned, `IMAGE WARP_H` and `IMAGE WARP_V` lay it into a trapezoid, such as a wall seen from the side. `IMAGE RESIZE_FAST` and `IMAGE ROTATE_FAST` are quicker and coarser.

```basic
IMAGE RESIZE 0, 0, 100, 100, 200, 0, 300, 300
IMAGE ROTATE 0, 0, 100, 100, 200, 320, 45
```

`SPRITE LOADBMP` and `SPRITE LOADPNG` make a sprite from a file.

`LOAD FONT "tiny.fnt"` puts a font in the place of font 8 until the program ends. The file looks like a `DefineFont #8` block in a program, and may have comments and blank lines.

## Saving the screen

`SAVE PNG "name.png"` saves the surface, `SAVE IMAGE` a bitmap, with a palette when it has up to 256 colours. After `OPTION PRINTSCREEN ON`, Print Screen and Ctrl-\ save the screen as `SCREEN_yyyymmdd_hhmmss.png` in the current directory, a `.bmp` under a PicoMite simulation. `OPTION PRINTSCREEN FORMAT` chooses.

## Which way y counts

y counts from the top. `OPTION Y_AXIS UP` counts it from the bottom until the program ends, as on the Colour Maximite 2. Text and images are not turned over by it, but what `IMAGE ROTATE`, `IMAGE WARP_H`, `IMAGE WARP_V`, `BLIT FLASH` and `BLIT MEMORY` draw is.

## Placing and scaling a window

```basic
GRAPHICS WINDOW id, width, height [, x] [, y] [, title$] [, scale] [, interrupt]
```

Leave `x` and `y` out, or pass -1, and the window is centred. `scale` multiplies the pixel size, which is how a 320x240 program fills a modern display. A window that would not fit is scaled down automatically, in whole steps above 2 and in steps of 0.05 below.

## Reacting to the window

```basic
GRAPHICS WINDOW 0, 640, 480, , , "Demo", 2, my_events

SUB my_events(window_id%, event_id%)
  IF event_id% = WINDOW_EVENT_CLOSE THEN QUIT
END SUB
```

The constants are defined for you: `WINDOW_EVENT_CLOSE`, `WINDOW_EVENT_FOCUS_GAINED`, `WINDOW_EVENT_FOCUS_LOST`, `WINDOW_EVENT_MINIMISED`, `WINDOW_EVENT_MAXIMISED`, `WINDOW_EVENT_RESTORED`. Without a handler, closing the window ends the program.

`GRAPHICS LIST` shows what exists, `GRAPHICS DESTROY id` or `GRAPHICS DESTROY ALL` clears up.

## PRINT does not draw

`PRINT` writes to the terminal, always, even with a window open and selected, and even while simulating a Colour Maximite 2. `TEXT` puts text on a surface.

On a Colour Maximite 2 the two are the same thing.

## HRES and VRES

With no surface selected they describe the terminal in pixels of a nominal 8x12 character cell: an 80 by 40 terminal reports 640 by 480. `MM.INFO(HRES C)` and `MM.INFO(VRES C)` give characters. With a surface selected they describe the surface.

## MODE and PAGE

Both come back when you start the interpreter as a Colour Maximite 2, and `MODE` also as a PicoMite. See [Colour Maximite 2 programs](cmm2.md) and [PicoMite programs](picomite.md).
