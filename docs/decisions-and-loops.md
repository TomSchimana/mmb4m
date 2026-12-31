# Decisions and loops

Let a program choose between ways, repeat its work and stop at the right moment.

![Seven rows of coloured squares, each one square longer, beside the two loops that draw them](images/decisions-and-loops.webp)

```basic
FOR n = 1 TO 5
  IF n MOD 2 = 0 THEN
    PRINT n; " is even"
  ELSE
    PRINT n; " is odd"
  ENDIF
NEXT
```

```text
 1 is odd
 2 is even
 3 is odd
 4 is even
 5 is odd
```

## Choose

A short decision fits on one line, `IF lives = 0 THEN PRINT "Game over"`. For several cases use `ELSEIF`, or `SELECT CASE` when they all ask about the same value:

```basic
FOR i = 1 TO 4
  READ age
  SELECT CASE age
    CASE 0 TO 5
      PRINT age; " free"
    CASE 6 TO 17, IS > 66
      PRINT age; " half price"
    CASE ELSE
      PRINT age; " full price"
  END SELECT
NEXT
DATA 4, 12, 40, 70
```

```text
 4 free
 12 half price
 40 full price
 70 half price
```

`CHOICE` picks one of two values inside a line:

```basic
n = 1
PRINT n; CHOICE(n = 1, " message", " messages")
```

```text
 1 message
```

## Repeat

| Loop | Use it when |
| --- | --- |
| `FOR i = 1 TO 10` … `NEXT` | you know how often |
| `FOR i = 10 TO 0 STEP -2` … `NEXT` | you count in steps or down |
| `DO WHILE x < 10` … `LOOP` | the check comes first |
| `DO` … `LOOP UNTIL x = 10` | it has to run at least once |
| `DO` … `LOOP` | it runs until `EXIT DO` or `Ctrl-C` |

`EXIT FOR` and `EXIT DO` leave the loop, `CONTINUE FOR` and `CONTINUE DO` go on with its next round:

```basic
FOR i = 1 TO 100
  IF i MOD 3 THEN CONTINUE FOR
  IF i > 12 THEN EXIT FOR
  PRINT i;
NEXT
PRINT
```

```text
 3 6 9 12
```

## Wait without heating the computer

A loop that waits for a key uses a whole processor core. `PAUSE` gives it a rest:

```basic
DO
  k$ = INKEY$
  PAUSE 10
LOOP UNTIL k$ <> ""
```

`PAUSE 10` waits ten milliseconds, too short to notice.

## Limits

128 `FOR` and 128 `DO` loops can stand inside each other. A loop in a `SUB` belongs to that `SUB`, so `EXIT FOR` there cannot end the loop that called it.
