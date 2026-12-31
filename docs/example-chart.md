# A chart from a table

Read a CSV file and turn it into a bar chart you can put into a letter or on a page.

You have a table from a spreadsheet with two columns, a name and a number. The program finds the scale on its own and saves the picture.

![A bar chart with six months. The highest bar is orange, the others are blue](images/example-chart.webp)

## Try it

1. Save the program below as `chart.bas`.
2. Put a table beside it as `sales.csv`:

   ```text
   month,sales
   Jan,120
   Feb,95
   Mar,180
   ```

3. Run it, with the name of another file if you like:

   ```sh
   mmbasic chart.bas
   mmbasic chart.bas costs.csv
   ```

`chart.png` is the result.

## How it works

**Read first, draw later.** The program must know the largest value before it can draw the first bar. So the loop fills two arrays and keeps the maximum. It takes up to 50 rows.

**A value becomes a height** by dividing it by the top line and multiplying with the height there is:

```basic
top = 320
FOR i = 1 TO 3
  READ v
  PRINT v; " is"; CINT(v / top * 280); " pixels high"
NEXT
DATA 120, 180, 310
```

```text
 120 is 105 pixels high
 180 is 158 pixels high
 310 is 271 pixels high
```

**A top line that reads well.** The top line is four round steps high, such as 100, 200, 300 and 400. The logarithm finds out whether the steps are ones, tens or hundreds.

**The highest bar** gets another colour with `CHOICE`, in the line that draws it.

**`SAVE PNG`** writes what the window shows. After that the program ends and the window closes.

## The whole program

```basic title="chart.bas"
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
```

## Make it yours

- **Keep the window open** with `DO : PAUSE 20 : LOOP UNTIL INKEY$ <> ""` as the last line.
- **Names with commas** need the longer form of `FIELD$`, see [CSV and JSON](csv-and-json.md#read-a-table).
- **A line in place of bars.** Draw `LINE AA` from the top of one bar to the top of the next.
