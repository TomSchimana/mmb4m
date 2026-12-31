# Work with text

Join, cut, search and format text, and go beyond 255 characters where you need to.

![The letters of Hello world with their places from 1 to 11, and which of them LEFT$ and MID$ take](images/strings.webp)

```basic
full$ = "Ada Lovelace"
PRINT LEFT$(full$, 3), RIGHT$(full$, 8), MID$(full$, 5, 4)
PRINT LEN(full$), UCASE$(full$), INSTR(full$, "Love")
```

```text
Ada	Lovelace	Love
 12	ADA LOVELACE	 5
```

The first character has the number 1. `INSTR` gives 0 when it finds nothing.

## Join and repeat

`+` joins text. A number becomes text with `STR$`, and text a number with `VAL`:

```basic
n = 42
PRINT "Room " + STR$(n) + "a", VAL("42") + 1
PRINT STRING$(10, "-") + SPACE$(3) + "end"
```

```text
Room 42a	 43
----------   end
```

## Numbers that line up

```basic
FOR i = 1 TO 3
  READ item$, price
  PRINT item$; TAB(12); FORMAT$(price, "%8.2f"); "  "; STR$(i, 3, 0, "0")
NEXT
DATA "Tea", 3.5, "Coffee", 12, "Cake", 104.25
```

```text
Tea            3.50  001
Coffee        12.00  002
Cake         104.25  003
```

`"%8.2f"` means eight characters wide with two digits after the point. `STR$(i, 3, 0, "0")` fills up to three digits with zeros.

## Take a line apart

`FIELD$` gives one part of a line, `TRIM$` takes spaces off its ends:

```basic
line$ = "2026-05-01, Ulm ,21.5"
PRINT FIELD$(line$, 2, ",")
PRINT "[" + TRIM$("  both ends  ", " ", "B") + "]"
```

```text
Ulm
[both ends]
```

Without the last two values `TRIM$` works on the left side only.

## Search with a pattern

Give `INSTR` a variable as its last value and it searches with a regular expression. The variable gets the length of what was found:

```basic
text$ = "Order 4711 from May"
at = INSTR(text$, "[0-9]+", size)
PRINT MID$(text$, at, size)
```

```text
4711
```

## Characters

`CHR$(65)` is `A`, and `ASC("A")` is 65. `CHR$(34)` puts a quote into a text. `CHR$(UTF8 8364)` makes the euro sign, which the terminal shows. An umlaut or an emoji in a text counts as several characters in `LEN`, because it takes several bytes.

## Longer than 255 characters

A long string lives in an integer array. Each element holds 8 characters:

```basic
DIM INTEGER story(500)
FOR i = 1 TO 100
  LONGSTRING APPEND story(), "Once upon a time. "
NEXT
PRINT LLEN(story()), LINSTR(story(), "time"), LGETSTR$(story(), 1, 17)
```

```text
 1800	 13	Once upon a time.
```

`LONGSTRING PRINT story()` prints it, and `LONGSTRING LOAD`, `COPY`, `REPLACE`, `TRIM` and `UCASE` change it. The array above has room for about 4000 characters.
