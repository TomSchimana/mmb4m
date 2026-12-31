# Work with the shell

Run other programs, take arguments and hand a result back, so that a BASIC program is a tool like any other.

[![A program is started with a name, then without one, and the shell shows its exit code](images/shell.webp)](recordings/shell.cast)

```basic
SYSTEM "echo hello from the shell", answer$
PRINT "It said: "; answer$
```

```text
It said: hello from the shell
```

`SYSTEM` runs a command. With a variable behind it the output goes there, without one it goes to the terminal. For more than 255 characters give it a [long string](strings.md#longer-than-255-characters).

A third value gets the exit code:

```basic
SYSTEM "ls /nothing-here 2>/dev/null", answer$, code%
PRINT "Exit code"; code% <> 0
```

```text
Exit code 1
```

> [!WARNING]
> Never put text from somewhere else into a command. A name such as `x; rm -r ~` would be run as well.

## Arguments

What stands behind the program's name is in `MM.CMDLINE$`:

```basic title="greet.bas"
IF MM.CMDLINE$ = "" THEN
  PRINT "Usage: greet.bas <name>"
  END 1
ENDIF
name$ = FIELD$(MM.CMDLINE$, 1, " ")
PRINT "Hello " + name$
```

```sh
mmbasic greet.bas Ada
```

`END 1` ends the program with exit code 1, which tells the shell that something was wrong. An error does the same, and `Ctrl-C` gives 130.

## Read what another program says

Give `SYSTEM` a long string and go through it line by line:

```basic
DIM INTEGER list(1000), at = 1, found
SYSTEM "printf 'tea\nmilk\nbread\n'", list()
DO
  found = LINSTR(list(), CHR$(10), at)
  IF found = 0 THEN found = LLEN(list()) + 1
  PRINT "- "; LGETSTR$(list(), at, found - at)
  at = found + 1
LOOP UNTIL at > LLEN(list())
```

```text
- tea
- milk
- bread
```

The other way round, `mmbasic list.bas | sort` hands what your program prints to the next one. A pipe **into** a program works too. `LINE INPUT` gets the next line, and `EOF(#0)` is 1 when there is none left:

```basic title="count.bas"
DO WHILE NOT EOF(#0)
  LINE INPUT line$
  INC lines
  INC letters, LEN(line$)
LOOP
PRINT lines; " lines with"; letters; " characters"
```

```sh
printf 'tea\nmilk\n' | mmbasic count.bas
```

```text
tea
milk
 2 lines with 7 characters
```

`LINE INPUT` shows what it reads, from a pipe as from the keyboard.

## Environment

```basic
SETENV "GREETING", "Good morning"
SYSTEM "echo $GREETING", answer$
PRINT answer$
PRINT MM.INFO$(ENVVAR "GREETING")
```

```text
Good morning
Good morning
```

`SETENV` holds for the program and what it starts, not for the shell it came from.

## Change the folder

Each `SYSTEM` runs by itself, so a `cd` in it is forgotten at once. `CHDIR "games"` changes the folder for the program. At the prompt `!ls` runs a shell command, and `!cd games` is turned into `CHDIR` for you.

To start a program by its name alone, see [programs as commands](programs-as-commands.md).
