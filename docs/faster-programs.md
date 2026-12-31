# Faster programs

Turn on the compiler, find the slow part, and change what costs the most time.

```basic
OPTION COMPILE ON
```

Type this at the prompt. From the next `RUN` on MMBasic translates each statement once and then runs the translation. The results are the same.

These loops ran on one Linux computer, in milliseconds:

| What | Without | With |
| --- | --- | --- |
| counting the primes up to 20,000 | 55 | **26** |
| a million times `x = x + 1` | 72 | **43** |
| calculating a million elements of an array | 140 | **61** |

Loops and calculations gain the most. Drawing and `PRINT` gain little. `PRINT MM.INFO$(COMPILE)` shows how much of the last program was translated.

## Find the slow part

Measure before you change something:

```basic
TIMER = 0
FOR i = 1 TO 100000 : x = SQR(i) : NEXT
t = TIMER
PRINT "The loop took"; CINT(t); " ms"
```

`OPTION PROFILING ON` at the prompt measures for you and prints a report when the program ends.

## Let one command do the loop

This is the largest gain of all. A command that takes a whole array needs **1 ms** for what the loop above needs 61 ms for:

```basic
DIM a(999999)
MATH SCALE a(), 2, a()
MATH ADD a(), 1, a()
```

| In place of a loop | Use |
| --- | --- |
| over numbers | `MATH`, `ARRAY SET`, `ARRAY ADD` |
| that sorts | `SORT` |
| that draws many shapes | arrays in `BOX`, `CIRCLE`, `LINE`, `PIXEL` |
| that copies pixels | `BLIT`, `IMAGE RESIZE` |
| that searches a long text | `LINSTR` |

## Small things that add up

- **Work before the loop.** What is the same in every round is calculated once, in front of it.
- **`INC x`** is quicker than `x = x + 1`.
- **`x * x`** is a little quicker than `x ^ 2`.
- **Leave early.** `EXIT FOR` as soon as the answer is known.
- **Text in one piece.** Build a line first and print it once.

Comments cost nothing worth counting, and with the compiler long names do not either. Keep them.

## Slow is sometimes right

A game needs 60 pictures a second and not more. `PAUSE 10` in the main loop keeps the computer cool, see [Animation](animation.md#give-the-computer-a-rest).

## Technically

A statement is translated the first time it runs, into code for a small machine inside MMBasic. A statement the translation does not know runs as before, so a program can be part one and part the other. `OPTION COMPILE SHADOW` runs both and compares the results, which is slow and there for finding defects.
