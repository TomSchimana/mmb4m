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
