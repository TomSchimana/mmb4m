# Arrays, sorting and maths

Keep many values under one name, and let one command work on all of them.

![A row of five numbers under one name, and a grid of five by three places](images/arrays.webp)

```basic
DIM temps(6) = (18.5, 21, 19.5, 24, 23, 17, 20)
PRINT "Mean"; MATH(MEAN temps())
PRINT "From"; MATH(MIN temps()); " to"; MATH(MAX temps())
SORT temps()
MATH V_PRINT temps()
```

```text
Mean 20.42857143
From 17 to 24
  17.0000,   18.5000,   19.5000,   20.0000,   21.0000,   23.0000,   24.0000
```

`DIM temps(6)` makes **seven** elements, 0 to 6. With `OPTION BASE 1` as the first line counting starts at 1.

## Rows and columns

An array can have up to 8 dimensions:

```basic
DIM INTEGER board(2, 2)
board(1, 1) = 5
FOR y = 0 TO 2
  FOR x = 0 TO 2
    PRINT board(x, y);
  NEXT
  PRINT
NEXT
```

```text
 0 0 0
 0 5 0
 0 0 0
```

## Sort one by another

The second array of `SORT` gets the old places, so a list of names can follow a list of points:

```basic
DIM name$(3) = ("Ada", "Bo", "Cleo", "Dan")
DIM points(3) = (12, 40, 7, 25)
DIM INTEGER place(3)
SORT points(), place(), 1
FOR i = 0 TO 3
  PRINT points(i); " "; name$(place(i))
NEXT
```

```text
 40 Bo
 25 Dan
 12 Ada
 7 Cleo
```

The `1` at the end sorts from high to low. A `2` there ignores upper and lower case.

## Change all at once

These are much faster than a loop:

| Command | What it does |
| --- | --- |
| `ARRAY SET 0, a()` | fills every element with 0 |
| `ARRAY ADD a(), 5, b()` | adds 5 to each and puts the result into `b()` |
| `MATH SCALE a(), 2, b()` | multiplies each by 2 |
| `MATH INTERPOLATE a(), b(), 0.5, c()` | goes halfway from `a()` to `b()` |
| `ARRAY SLICE a(), 2, , b()` | takes all elements `a(2, ...)` out of a table |
| `ARRAY INSERT a(), 2, , b()` | puts them back |

With `ARRAY ADD` and `MATH SCALE` `a()` and `b()` can be the same array. `MATH INTERPOLATE` needs another one for its result.

## Make it longer

```basic
DIM scores(2) = (5, 6, 7)
REDIM PRESERVE scores(4)
scores(4) = 9
MATH V_PRINT scores()
```

```text
   5.0000,    6.0000,    7.0000,    0.0000,    9.0000
```

Without `PRESERVE` the old values are gone. `ERASE scores` removes the array.

## More maths

`MATH()` also knows `SUM`, `MEDIAN`, `SD`, `CORREL`, `DOTPRODUCT` and `MAGNITUDE`. `MATH M_MULT`, `M_INVERSE` and `M_TRANSPOSE` work on matrices, `MATH FFT` finds the frequencies in a signal. The [PicoMite manual](manuals.md) describes each of them.

```basic
DIM x(3) = (1, 2, 3, 4), y(3) = (2.1, 3.9, 6.2, 7.8)
PRINT MATH(SUM x()), MATH(MEDIAN x()), STR$(MATH(CORREL x(), y()), 0, 4)
```

```text
 10	 2.5	0.9978
```
