# Programs that start by themselves

Let MMBasic begin with your program, and start it again when it hangs.

## At every start

```basic
OPTION AUTORUN ON
```

From now on `mmbasic` without a file name runs `AUTORUN.BAS` from [MMBasic's folder](your-files.md). A menu of your programs is a good one:

```basic title="AUTORUN.BAS"
CHDIR MM.INFO$(ENVVAR "HOME")
PRINT "1  Clock"
PRINT "2  Notes"
PRINT "0  Prompt"
INPUT "Which"; n
SELECT CASE n
  CASE 1 : RUN "basic/clock.bas"
  CASE 2 : RUN "basic/notes.bas"
END SELECT
```

`OPTION AUTORUN OFF` ends it. If the program does not let you out, `Ctrl-C` does.

## When the computer starts

Your desktop can start a terminal with a program after you log in. On a Mac put a file that ends in `.command` into **System Settings → General → Login Items**:

```sh
#!/bin/sh
exec "$HOME/bin/mmbasic" "$HOME/basic/clock.bas"
```

Make the file startable with `chmod +x`. `which mmbasic` shows the right path if yours is another one.

On Linux, with a program that needs no window, a line in `crontab -e` does it:

```text
@reboot $HOME/.local/bin/mmbasic $HOME/basic/server.bas
```

## Start again when it hangs

A program that runs for weeks can watch itself. This works for your `AUTORUN.BAS`, with `OPTION AUTORUN ON`:

```basic
DO
  WATCHDOG 5000
  ' the work
  PAUSE 1000
LOOP
```

`WATCHDOG 5000` says: if I do not say this again within five seconds, start MMBasic again. MMBasic then runs `AUTORUN.BAS`, and `MM.WATCHDOG` is 1 there. `WATCHDOG OFF` ends it.

Any other program ends with `Watchdog timeout` and the exit code 1. A shell script or a service of your system can take that as the sign to start it again.

`CPU RESTART` starts MMBasic again on purpose, and `AUTORUN.BAS` with it. The computer is never restarted by either.
