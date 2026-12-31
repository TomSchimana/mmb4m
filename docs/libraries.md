# Libraries and several files

Keep subroutines you use often in a file of their own, and bring them into every program.

```basic title="boxes.inc"
SUB Headline(t$)
  PRINT t$
  PRINT STRING$(LEN(t$), "=")
END SUB
```

```basic
#INCLUDE "boxes.inc"
Headline "Shopping list"
```

```text
Shopping list
=============
```

`#INCLUDE` puts the file in at that place. It is looked for beside the program.

## A library for every program

`LIBRARY SAVE` at the prompt adds the current program to a library that is always there:

```text
> LOAD "boxes.inc"
> LIBRARY SAVE
```

Every program you run from now on knows `Headline`. At the prompt it works after the first `RUN`. `LIBRARY SAVE` takes the program out of the prompt, the file stays.

| Command | What it does |
| --- | --- |
| `LIBRARY SAVE` | adds the current program |
| `LIBRARY LIST` | shows what is in it |
| `LIBRARY DELETE` | empties it |
| `LIBRARY DISK SAVE "tools.lib"` | keeps it as a file |
| `LIBRARY DISK LOAD "tools.lib"` | brings it back |

> [!TIP]
> A program you want to give away should use `#INCLUDE`. A library of yours is not on the other computer.

A program can bring its own library with `LIBRARY LOAD "boxes.inc"` as its first line. It stays for the programs after it.

## Go on with another program

`CHAIN "part2.bas"` runs another program and keeps the variables. That splits something large into parts, such as a menu and its games. `RUN "part2.bas"` starts it with nothing in its variables.

## Values for next time

`VAR SAVE` keeps variables when the program ends, `VAR RESTORE` brings them back:

```basic
VAR RESTORE
INC starts%
PRINT "Started"; starts%; " times"
VAR SAVE starts%
```

```text
Started 1 times
```

If an array was saved, `DIM` it before `VAR RESTORE`. `VAR CLEAR` empties the store. All programs share it, so give the variables names that no other program uses.
