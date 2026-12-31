# All functions

Every function and operator in one place, with a line on what it gives back.

A name that ends in `$` gives text. The full syntax is in the [manuals](manuals.md).

## Numbers

| Function | What it gives |
| --- | --- |
| `ABS(x)`, `SGN(x)` | the value without its sign, the sign as -1, 0 or 1 |
| `INT(x)`, `FIX(x)`, `CINT(x)` | rounded down, cut off, rounded |
| `SQR(x)`, `EXP(x)`, `LOG(x)` | square root, e to the power of x, natural logarithm |
| `SIN(x)`, `COS(x)`, `TAN(x)` | of an angle in radians, or degrees after `OPTION ANGLE DEGREES` |
| `ASIN(x)`, `ACOS(x)`, `ATN(x)`, `ATAN2(y, x)` | the angle |
| `RAD(x)`, `DEG(x)`, `PI` | turns degrees into radians and back, 3.14159 |
| `MIN(a, b, ...)`, `MAX(a, b, ...)` | the smallest, the largest |
| `RND` | a random number from 0 up to 1 |
| `MATH(...)` | `SUM`, `MEAN`, `MEDIAN`, `SD`, `MAX` and more of a whole array |
| `DISTANCE(...)` | what a distance sensor measures, on a board only |

## Text

| Function | What it gives |
| --- | --- |
| `LEN(a$)` | the number of characters |
| `LEFT$(a$, n)`, `RIGHT$(a$, n)`, `MID$(a$, n, m)` | a part of it |
| `INSTR(a$, b$)` | where b$ stands in it, 0 when it is not there |
| `FIELD$(a$, n, ",")` | the n-th part between separators |
| `UCASE$(a$)`, `LCASE$(a$)` | large and small letters |
| `TRIM$(a$, " ", "B")` | without spaces at both ends |
| `CHR$(n)`, `ASC(a$)` | the character of a number, the number of a character |
| `STRING$(n, "-")`, `SPACE$(n)` | the same character n times |
| `STR$(x, 5, 2)`, `FORMAT$(x, "%.2f")` | a number as text, with places |
| `VAL(a$)` | text as a number |
| `HEX$(n)`, `BIN$(n)`, `OCT$(n)`, `BASE$(b, n)` | a number in another base |
| `BYTE(a$, n)` | the n-th character as a number |
| `STR2BIN(...)`, `BIN2STR$(...)` | numbers from bytes and back |

More on all of them is on [Strings](strings.md).

## Long strings

| Function | What it gives |
| --- | --- |
| `LLEN(a%())` | the number of characters |
| `LGETSTR$(a%(), n, m)`, `LGETBYTE(a%(), n)` | a part, one character |
| `LINSTR(a%(), b$)` | where b$ stands |
| `LCOMPARE(a%(), b%())` | -1, 0 or 1, for sorting |
| `LINPUT(a%(), n, #f)` | reads from a file into it |

## Decisions and calls

| Function | What it gives |
| --- | --- |
| `CHOICE(test, a, b)` | a when the test is true, otherwise b |
| `EVAL(a$)` | the value of an expression in a string |
| `CALL(a$, ...)` | what the function with that name gives |
| `BOUND(a(), 1)` | the last element of an array |
| `STRUCT(...)` | the size, the place and the fields of a [record](records.md) |

## Date and time

| Function | What it gives |
| --- | --- |
| `DATE$`, `TIME$` | now, as `31-12-2026` and `18:30:00` |
| `DAY$(date$)` | the day of the week |
| `EPOCH(NOW)`, `DATETIME$(n)` | seconds since 1970 in your local time, and back to a date |
| `TIMER` | milliseconds since the start, or since you set it |

## Files and data

| Function | What it gives |
| --- | --- |
| `EOF(#1)`, `LOF(#1)`, `LOC(#1)` | whether the end is reached, the size, the place |
| `INPUT$(n, #1)` | the next n characters |
| `DIR$("*.bas")` | the first file that fits, `DIR$()` the next |
| `CWD$` | the current folder |
| `JSON$(a%(), "main.temp")` | one value out of [JSON](csv-and-json.md) |
| `SQL(...)` | rows and columns of a [query](databases.md) |

## Window and drawing

| Function | What it gives |
| --- | --- |
| `RGB(r, g, b)`, `RGB(RED)` | a colour |
| `PIXEL(x, y)` | the colour at a place |
| `MM.HRES`, `MM.VRES` | width and height |
| `SPRITE(...)`, `TILEMAP(...)`, `FRAME(...)`, `DRAW3D(...)`, `RAY(...)`, `MAP(n)` | the state of [sprites](sprites.md), [tile maps](tile-maps.md) and the others |
| `CTRLVAL(#n)`, `MSGBOX(...)` | the value of a [control](window-controls.md), an answer |
| `GETSCANLINE` | the line the picture is at |

## Input

| Function | What it gives |
| --- | --- |
| `INKEY$` | [the key](keyboard-and-mouse.md) that was pressed |
| `KEYDOWN(n)` | the keys that are held |
| `MOUSE(...)`, `CLICK(...)`, `TOUCH(...)` | the mouse and the finger |
| `DEVICE(GAMEPAD 1, B)` | [a controller](controllers.md) |
| `CLASSIC(...)`, `NUNCHUK(...)` | a controller, with `-s` |
| `GPS(...)` | [a receiver](printing-and-serial.md#gps) |

## In PRINT

`TAB(n)` goes to a column, `@(x, y)` to a pixel, `@C(x, y)` to a character. `POS` is the column the cursor is in.

## Bits and memory

`BIT(a, n)` is one bit of a number and `FLAG(n)` one of 64 switches, `MM.FLAGS` all of them. `PEEK(...)` reads memory.

## Operators

| Operator | What it does |
| --- | --- |
| `+` `-` `*` `/` `^` | calculates |
| `\` `MOD` | divides without a rest, gives the rest |
| `=` `<>` `<` `>` `<=` `>=` | compares |
| `AND` `OR` `XOR` | joins bits and tests |
| `NOT` `INV` | turns a test around, turns every bit |
| `<<` `>>` `>>>` | shifts bits. `>>>` keeps the sign |

## What MMBasic knows about itself

`MM.VER`, `MM.DEVICE$`, `MM.CMDLINE$`, `MM.ERRNO`, `MM.ERRMSG$`, `MM.ERRLINE`, `MM.WATCHDOG` and `MM.INFO(...)` are on [their own page](mm-info.md).

`PIN(`, `PORT(`, `PULSIN(`, `SPI(` and `TEMPR(` belong to boards and stop with `Not supported on this platform`.
