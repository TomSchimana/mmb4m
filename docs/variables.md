# Variables and numbers

Keep numbers and text under a name, and choose how exact a number is.

![A program at the prompt, and the table of its variables with their types](images/variables.webp)

```basic
price = 19.9
count% = 3
name$ = "Ada"
PRINT name$; " pays"; price * count%
```

```text
Ada pays 59.7
```

A variable exists from the first time you use it. The sign behind the name says what it holds.

| Sign | Holds | Example |
| --- | --- | --- |
| none or `!` | a number with a fraction, about 15 digits | `price = 19.9` |
| `%` | a whole number of 64 bits | `count% = 3` |
| `$` | text of up to **255 characters** | `name$ = "Ada"` |

Upper and lower case do not matter, `Count%` and `count%` are the same. A name has up to 32 characters.

## Declare them

`DIM` makes variables before their first use, with a type and a first value:

```basic
OPTION EXPLICIT
DIM INTEGER count = 3
DIM FLOAT price = 19.9
DIM STRING name = "Ada", town = "Ulm"
CONST TAX = 0.19
PRINT name; " in "; town; " pays"; price * count * (1 + TAX)
```

```text
Ada in Ulm pays 71.043
```

With `OPTION EXPLICIT` a name you never declared is an error. That finds every typing mistake in a name, so it is worth the first line of any longer program. `CONST` makes a value that nothing can change.

## Calculate

```basic
PRINT 7 / 2, 7 \ 2, 7 MOD 2, 2 ^ 10
PRINT &HFF, &B1010, HEX$(255), BIN$(10)
PRINT INT(2.7), CINT(2.7), FIX(-2.7), ABS(-3)
PRINT MAX(3, 9, 4), MIN(3, 9, 4), SQR(2)
```

```text
 3.5	 3	 1	 1024
 255	 10	FF	1010
 2	 3	-2	 3
 9	 3	 1.414213562
```

| Write | For |
| --- | --- |
| `+ - * /` | the four basic operations, `/` always gives the fraction |
| `\` and `MOD` | whole division and what is left over |
| `^` | a power |
| `AND`, `OR`, `XOR`, `INV` | the bits of a whole number |
| `<<`, `>>`, `>>>` | moving bits, `>>>` keeps the sign |
| `NOT` | turns true into false |

A comparison gives 1 for true and 0 for false. `INT` cuts down, `CINT` rounds, `FIX` cuts towards zero.

## Change one in place

```basic
score = 10
INC score
INC score, 5
line$ = "abc"
INC line$, "def"
PRINT score, line$
```

```text
 16	abcdef
```

`INC` is shorter than `score = score + 5` and faster.

## Random numbers

`RND` gives a number from 0 up to 1. `INT(RND * 6) + 1` throws a die.

Put `RANDOMIZE` at the start of the program. Without it the same numbers come at every start. That helps while you look for a fault, and so does `RANDOMIZE 42`, which gives a fixed row of its own.

Text has [a page of its own](strings.md), and many values under one name are an [array](arrays.md).
