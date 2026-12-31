# What MMB4M adds

See the commands a computer has and a PicoMite or a Colour Maximite 2 does not.

A program that uses one of these will not run on the machines. Ask with [`MM.DEVICE$`](compatibility.md#one-program-for-both-sides) if it should run on both sides.

## From MMBasic for Linux

| Command | For |
| --- | --- |
| `GRAPHICS` | [windows and buffers](graphics.md), several at once |
| `CONSOLE` | [colour and place](terminal.md) in the terminal |
| `SYSTEM`, `SETENV`, `!` | [the shell](shell.md) |
| `DEVICE GAMEPAD` | [controllers](controllers.md) |
| `END n`, `QUIT n` | an [exit code](programs-as-commands.md#arguments-and-results) |
| `ERROR text$, n` | an error with a number of your own |
| `OPTION EDITOR` | [an editor of your choice](your-own-editor.md) |
| `OPTION SIMULATE`, `-s` | runs as a machine |
| `OPTION CODEPAGE` | characters above 127 for the terminal |
| `CHR$(UTF8 n)` | any character of Unicode |
| `PRINT @C(x, y)` | a place counted in characters |

`CHR$(UTF8 ...)` prints what no font of a machine has:

```basic
PRINT CHR$(UTF8 &H2665); " "; CHR$(UTF8 &H266B); " "; CHR$(UTF8 &H1F40D)
```

```text
♥ ♫ 🐍
```

## From MMB4M itself

| Command | For |
| --- | --- |
| `OPTION EDITOR` with your own command | nvim and any other editor |
| `mmbasic --status`, `--help topic` | what is set, and help in the shell |
| `OPEN "LPT1:"` | [your printer](printing-and-serial.md) |
| more [memory](limits.md) | 128 MB and as much as you give it |

## From the newest PicoMite

`FRAME`, `TILEMAP`, `DRAW3D`, `RAY`, `SQL`, `THREAD`, `WEB` and `OPTION COMPILE` come from version 8 of MMBasic. They work here without `-s`. A Colour Maximite 2 and older boards do not have all of them.

## Two small ones

- **`PEEK(DATAPTR)`** and `POKE DATAPTR` remember and restore the place where `READ` goes on.
- **`RUN`** takes an expression, `RUN folder$ + "game.bas"`.
