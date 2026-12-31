# Windows and surfaces

Open a window, draw into it and react when somebody closes it.

```basic
GRAPHICS WINDOW 0, 640, 480, , , "My first window"
GRAPHICS WRITE 0
CLS RGB(20, 20, 60)
CIRCLE 320, 240, 100, 5, 1, RGB(WHITE), RGB(RED)
TEXT 320, 400, "Press a key", "CM", 4, 1, RGB(WHITE), -1
DO : PAUSE 10 : LOOP UNTIL INKEY$ <> ""
```

![A dark blue window with a red disc in a white ring, and the words Press a key below it](images/graphics.webp)

`GRAPHICS WINDOW` opens the window with the number 0. `GRAPHICS WRITE 0` sends everything you draw from then on into it. Without that line a drawing command stops with `Invalid graphics write surface`.

## Places in the window

`0, 0` is the corner at the **top left**. The first number goes to the right, the second down. `MM.HRES` and `MM.VRES` are the width and height.

`OPTION Y_AXIS UP` counts from the bottom instead, until the program ends.

## Size and place

```text
GRAPHICS WINDOW id, width, height [, x] [, y] [, title$] [, scale] [, interrupt]
```

- **Place.** Leave `x` and `y` out, and the window is centred.
- **Scale.** `GRAPHICS WINDOW 0, 320, 240, , , "Big pixels", 3` shows each pixel as a block of three by three. A window that does not fit the screen is made smaller.
- **Several.** Each window has a number from 0 to 255. Buffers and [sprites](sprites.md) take theirs from the same row.

`GRAPHICS LIST` at the prompt shows what is open, `GRAPHICS DESTROY 0` closes one and `GRAPHICS DESTROY ALL` every one.

## Draw where nobody sees it

A buffer is a surface that is not on the screen. Draw a whole picture there and copy it to the window at once, and nothing flickers:

```basic
GRAPHICS WINDOW 0, 320, 240
GRAPHICS BUFFER 1, 320, 240
GRAPHICS WRITE 1
FOR x = 0 TO 300 STEP 4
  CLS
  BOX x, 100, 20, 40, 1, RGB(WHITE), RGB(ORANGE)
  GRAPHICS COPY 1 TO 0
  PAUSE 10
NEXT
```

`GRAPHICS COPY 1 TO 0, , 1` leaves black pixels out, so what is in the window shows through. [Animation](animation.md) goes on from here.

## When the window is closed

Without more code the program ends. A `SUB` of your own can save something first:

```basic
GRAPHICS WINDOW 0, 320, 240, , , "Close me", 2, WindowEvent
GRAPHICS WRITE 0
DO : PAUSE 50 : LOOP UNTIL INKEY$ <> ""

SUB WindowEvent(id%, event%)
  IF event% = WINDOW_EVENT_CLOSE THEN
    PRINT "Goodbye"
    END
  ENDIF
END SUB
```

`WINDOW_EVENT_FOCUS_LOST`, `FOCUS_GAINED`, `MINIMISED`, `MAXIMISED` and `RESTORED` are the others. They are good for pausing a game. These names have a value only in this `SUB`.

## PRINT stays in the terminal

`PRINT` does not write into a window you opened. `TEXT` does, see [text and fonts](text-and-fonts.md). After `OPTION CONSOLE BOTH` `PRINT` writes into both.

## Save what you drew

```basic
GRAPHICS WINDOW 0, 320, 240
GRAPHICS WRITE 0
CIRCLE 160, 120, 80, 1, 1, RGB(WHITE), RGB(GREEN)
SAVE PNG "circle.png"
```

`SAVE IMAGE` writes a BMP file. After `OPTION PRINTSCREEN ON` the Print Screen key or `Ctrl-\` saves the window while a program runs.
