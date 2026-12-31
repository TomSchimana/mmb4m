# Programs as commands

Start a BASIC program by its name, like `ls`, and use it with other tools.

```basic title="lines.bas"
#!/usr/bin/env mmbasic
IF MM.CMDLINE$ = "" THEN PRINT "Use: lines.bas <file>" : END 2
OPEN MM.CMDLINE$ FOR INPUT AS #1
DO WHILE NOT EOF(#1)
  LINE INPUT #1, line$
  INC n
LOOP
PRINT n; " lines"
```

```sh
chmod +x lines.bas
./lines.bas letter.txt
```

## How it works

1. The first line tells the shell what runs the file. `/usr/bin/env mmbasic` finds `mmbasic` wherever it is installed.
2. `chmod +x` allows the file to be started.
3. Moved to `~/.local/bin/lines`, or `~/bin/lines` on a Mac, it starts from everywhere as `lines`.

The file needs Unix line endings. MMBasic's own editor writes them as soon as the first line begins with `#!`. If another editor left those of Windows, the shell says `env: 'mmbasic\r': No such file or directory`. Save the file once in MMBasic's editor, with `F1`, and it works.

## Arguments and results

`MM.CMDLINE$` has everything behind the name. `FIELD$` takes one word out of it:

```basic
DIM first$ = FIELD$(MM.CMDLINE$, 1, " ")
IF first$ = "" THEN PRINT "Give me a file." : END 2
PRINT "File: " + first$
```

| Exit code | When |
| --- | --- |
| 0 | the program came to its end |
| the number behind `END` | `END 2` |
| 1 | it stopped with an error |
| 130 | somebody pressed `Ctrl-C` |

So `lines.bas letter.txt && echo done` works as with any tool.

## Run it at fixed times

On Linux and a Mac `crontab -e` opens your list of jobs. This line runs a program every morning at seven:

```text
0 7 * * * /home/ada/.local/bin/mmbasic /home/ada/basic/report.bas
```

Write full paths, because such a job knows neither your folder nor your `PATH`.

A larger tool with everything in it is [a shell tool](example-shell-tool.md). For the commands `SYSTEM` and `SETENV` see [the shell](shell.md).
