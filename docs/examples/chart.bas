' Reads a table and draws it as a bar chart, chart.png
OPTION EXPLICIT
OPTION BASE 0
CONST W = 720, H = 400, LEFTSIDE = 70, FLOOR = 340
DIM INTEGER n, i, x, wide, high
DIM name$(49) LENGTH 20, value(49), top, best, line$

OPEN CHOICE(MM.CMDLINE$ = "", "sales.csv", MM.CMDLINE$) FOR INPUT AS #1
LINE INPUT #1, line$                     ' the headings
DO WHILE NOT EOF(#1) AND n < 50
  LINE INPUT #1, line$
  IF line$ <> "" THEN
    name$(n) = LEFT$(FIELD$(line$, 1, ","), 20)
    value(n) = VAL(FIELD$(line$, 2, ","))
    best = MAX(best, value(n))
    INC n
  ENDIF
LOOP
CLOSE #1
IF n = 0 OR best <= 0 THEN PRINT "Nothing to draw." : END 1
top = 4 * 10 ^ INT(LOG(best / 4) / LOG(10))
top = top * (INT(best / top) + 1)        ' four even steps up to the top line

GRAPHICS WINDOW 0, W, H, , , "Chart"
GRAPHICS WRITE 0
CLS RGB(WHITE)
FOR i = 0 TO 4                           ' five lines with their value
  x = FLOOR - i * 70
  LINE LEFTSIDE, x, W - 20, x, 1, RGB(205, 210, 220)
  TEXT LEFTSIDE - 8, x, STR$(top * i / 4), "RM", 1, 1, RGB(90, 95, 110), -1
NEXT
wide = (W - LEFTSIDE - 20) / n
FOR i = 0 TO n - 1
  x = LEFTSIDE + i * wide
  high = value(i) / top * 280
  BOX x + wide * 0.15, FLOOR - high, wide * 0.7, high, 0, , CHOICE(value(i) = best, RGB(230, 110, 40), RGB(60, 110, 200))
  TEXT x + wide / 2, FLOOR - high - 10, STR$(value(i)), "CM", 1, 1, RGB(40, 44, 60), -1
  TEXT x + wide / 2, FLOOR + 16, name$(i), "CM", 1, 1, RGB(40, 44, 60), -1
NEXT
SAVE PNG "chart.png"
PRINT "Saved chart.png with"; n; " bars."
