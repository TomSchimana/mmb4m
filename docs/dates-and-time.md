# Dates, time and timers

Work with dates, measure time and let something happen every second.

![A calendar of December 2026 drawn by a program, the 24th is marked](images/dates-and-time.webp)

```basic
PRINT DAY$("24-12-2026")
days = (EPOCH("24-12-2026 00:00:00") - EPOCH("01-10-2026 00:00:00")) / 86400
PRINT days; " days"
```

```text
Thursday
 84 days
```

`DATE$` is today as `31-12-2026`, `TIME$` the time as `18:05:00`. `EPOCH` turns both into seconds since 1970, so two of them can be compared or subtracted, and `DATETIME$` turns seconds back:

```basic
later = EPOCH("31-12-2026 23:59:30") + 45
PRINT DATETIME$(later)
```

```text
01-01-2027 00:00:15
```

`EPOCH(NOW)` and `DATETIME$(NOW)` are this moment. `EPOCH` counts in your local time, so other programs may give a number that differs by whole hours. `DATE$ =` and `TIME$ =` change only what MMBasic says until you quit, never the clock of the computer.

## Measure

`TIMER` counts milliseconds. Set it to 0 and read it later:

```basic
TIMER = 0
FOR i = 1 TO 100000 : NEXT
PRINT CHOICE(TIMER < 2000, "fast enough", "slow")
```

```text
fast enough
```

## Wait

`PAUSE 500` waits half a second. Keys typed meanwhile are not lost, and interrupts go on.

## Do something regularly

`SETTICK` calls a `SUB` again and again while the program does something else:

```basic
SETTICK 100, Tick
PAUSE 1050
SETTICK 0, 0
PRINT CHOICE(count >= 9, "about ten ticks", "too few")

SUB Tick
  INC count
END SUB
```

```text
about ten ticks
```

There are four of these timers. The number of one goes last, `SETTICK 1000, Clock, 2`. Keep such a `SUB` short, because the program stands still while it runs.

## Several things at once

A thread is a `SUB` that runs beside the program, with its own loops and pauses:

```basic
THREAD START 1, Count, "red", 30
THREAD START 2, Count, "blue", 50
THREAD WAIT 1
THREAD WAIT 2
PRINT "Both are done."

SUB Count(name$, wait)
  LOCAL i
  FOR i = 1 TO 3
    PRINT name$; i
    PAUSE wait
  NEXT
END SUB
```

Up to **16** can run beside the main program. They take turns between two statements, so nothing runs truly at the same time. `THREAD LOCK 1` and `THREAD UNLOCK 1` keep others out where several change the same variable.

## How exact it is

macOS and Linux do many things at once. A pause can last a millisecond or two longer than you asked. Set the speed of a game by `TIMER` and not by counting rounds, as [animation](animation.md) shows.
