# Find and handle errors

See where a program stopped, look into it while it runs, and let it go on after a mistake you expect.

[![A program stops with an error in line 5. EDIT opens it on that line, it is repaired and runs](images/finding-errors.webp)](recordings/finding-errors.cast)

```basic
DIM price(3)
price(4) = 10
```

```text
Error in line 2: Index out of bounds
```

The message names the line and the reason. `EDIT` then opens the file at that place.

## Look at variables

At the prompt the variables of the stopped program are still there. `PRINT price(0)` shows a value, `LIST VARIABLES` the names and types of all. Look before you type `EDIT`, because it clears them.

`OPTION EXPLICIT` as the first line makes every misspelt name an error. Without it, `prise = 5` is a new variable and nothing complains.

## Follow it line by line

`TRACE ON` prints the number of each line that runs, until `TRACE OFF`:

```basic
TRACE ON
x = 1
IF x = 2 THEN PRINT "two"
TRACE OFF
PRINT
```

```text
[2][3][4]
```

After an error, `TRACE LIST 10` at the prompt shows the last ten lines, also when tracing was off.

`LOG "x is " + STR$(x)` writes to a log file and not to the screen, which helps when a program fills the terminal. Start it with `mmbasic -l Info`, and find `mmb4l.log` in [MMBasic's folder](your-files.md).

## Go on after an error

`ON ERROR SKIP` lets the next statement fail. `MM.ERRNO` is then not 0, and `MM.ERRMSG$` says why:

```basic
ON ERROR SKIP
OPEN "settings.txt" FOR INPUT AS #1
IF MM.ERRNO THEN
  PRINT "Using the defaults: "; MM.ERRMSG$
ENDIF
```

```text
Using the defaults: No such file or directory
```

| Write | What it does |
| --- | --- |
| `ON ERROR SKIP 3` | the next three statements may fail |
| `ON ERROR IGNORE` | nothing stops the program any more |
| `ON ERROR ABORT` | back to normal |
| `ON ERROR CLEAR` | forgets the last error |

> [!WARNING]
> With `ON ERROR IGNORE` a program can go on for a long time after something went wrong. Use `SKIP` for the one statement you mean.

## Raise one yourself

```basic
ON ERROR SKIP 3
Pay -5
PRINT MM.ERRMSG$

SUB Pay(amount)
  IF amount < 0 THEN ERROR "An amount cannot be negative"
END SUB
```

```text
An amount cannot be negative
```

`SKIP` counts every statement that runs, also the ones inside a `SUB`, so it needs a higher number here.

## Find what is slow

`OPTION PROFILING ON` as the first line prints a report at the end of the program, with the commands it ran most and the time spent in each `SUB`. [Faster programs](faster-programs.md) shows what to do about it.

What the messages mean and how to solve the common ones is on [When something does not work](troubleshooting.md).
