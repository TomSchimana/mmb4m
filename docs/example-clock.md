# A clock with hands

Put a clock into a window of its own, with hands that you calculate yourself.

You want to see the time from across the room. The window shows the hours, the minutes and a red second hand, and the date below the middle.

![A dark blue clock face with white hands, a red second hand and the date](images/example-clock.webp)

## Try it

1. Save the program below as `clock.bas`.
2. Start it:

   ```sh
   mmbasic clock.bas
   ```

3. Any key ends it.

## How it works

**A point on a circle** is what every clock needs. An angle and a length become x and y with `SIN` and `COS`. The minus in front of `COS` is there because y counts down:

```basic
x = 200 + SIN(RAD(90)) * 150
y = 200 - COS(RAD(90)) * 150
PRINT CINT(x), CINT(y)
```

```text
 350	 200
```

90 degrees is three o'clock, and that is 150 pixels to the right of the middle.

**The hands** are all the same `SUB`, called with an angle, a length, a width and a colour. A minute is 6 degrees and an hour 30. Half a degree for each minute makes the hour hand creep on. `Hand` draws a filled shape with four corners, so a hand is as wide in every direction:

```text
Hand hours * 30 + minutes / 2, 100, 9, RGB(WHITE)
Hand minutes * 6 + seconds / 10, 145, 5, RGB(WHITE)
Hand seconds * 6, 160, 2, RGB(RED)
```

**Only when it changes.** The loop looks 20 times a second whether `TIME$` is another one, and draws only then. The clock needs almost no computer time.

**In a buffer.** The face is drawn anew each time. Because that happens in buffer 1, you see only the finished picture.

## The whole program

```basic title="clock.bas"
' A clock with hands, in a window of its own
OPTION EXPLICIT
CONST SIZE = 400, MIDDLE = SIZE / 2
DIM INTEGER i, hours, minutes, seconds
DIM a, b, old$

GRAPHICS WINDOW 0, SIZE, SIZE, , , "Clock"
GRAPHICS BUFFER 1, SIZE, SIZE
GRAPHICS WRITE 1

DO
  IF TIME$ <> old$ THEN
    old$ = TIME$
    hours = VAL(LEFT$(old$, 2))
    minutes = VAL(MID$(old$, 4, 2))
    seconds = VAL(RIGHT$(old$, 2))
    DrawFace
    Hand hours * 30 + minutes / 2, 100, 9, RGB(WHITE)
    Hand minutes * 6 + seconds / 10, 145, 5, RGB(WHITE)
    Hand seconds * 6, 160, 2, RGB(RED)
    CIRCLE MIDDLE, MIDDLE, 9, 1, 1, RGB(RED), RGB(RED)
    GRAPHICS COPY 1 TO 0
  ENDIF
  PAUSE 50
LOOP UNTIL INKEY$ <> ""

SUB DrawFace
  CLS RGB(18, 24, 44)
  CIRCLE MIDDLE, MIDDLE, 190, 4, 1, RGB(90, 120, 200), RGB(26, 34, 62)
  FOR i = 0 TO 59
    a = RAD(i * 6)
    b = CHOICE(i MOD 5 = 0, 166, 178)
    LINE AA MIDDLE + SIN(a) * b, MIDDLE - COS(a) * b, MIDDLE + SIN(a) * 184, MIDDLE - COS(a) * 184, CHOICE(i MOD 5 = 0, 4, 1), RGB(200, 210, 240)
  NEXT
  TEXT MIDDLE, 275, DATE$, "CM", 4, 1, RGB(150, 165, 210), -1
END SUB

' a hand that points to an angle in degrees, 0 is up
SUB Hand(angle, length, wide, colour)
  LOCAL r = RAD(angle), sx = COS(r) * wide / 2, sy = SIN(r) * wide / 2
  LOCAL tx = MIDDLE + SIN(r) * length, ty = MIDDLE - COS(r) * length
  LOCAL px(3) = (MIDDLE - sx, MIDDLE + sx, tx + sx, tx - sx)
  LOCAL py(3) = (MIDDLE - sy, MIDDLE + sy, ty + sy, ty - sy)
  POLYGON 4, px(), py(), colour, colour
END SUB
```

## Make it yours

- **Larger.** Change `SIZE` and the lengths, or add a scale to `GRAPHICS WINDOW`.
- **An alarm.** `IF LEFT$(TIME$, 5) = "07:00" THEN PLAY TONE 880, 880, 500` in the loop.
- **Another place.** Add the hours of its time zone to `hours`.
