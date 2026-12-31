# Options

Set MMBasic up once the way you like it, and it stays that way at every start.

```basic
OPTION COMPILE ON
OPTION TAB 2
OPTION LIST
```

`OPTION LIST` shows what you have changed, `OPTION LIST ALL` every option. `OPTION RESET TAB` sets one back and `OPTION RESET ALL` all of them.

## Options that are kept

| Option | What it does |
| --- | --- |
| `COMPILE ON` | [faster loops and calculations](faster-programs.md) |
| `EDITOR name` | which [editor](your-own-editor.md) `EDIT` opens |
| `AUTORUN ON` | runs [`AUTORUN.BAS`](start-by-itself.md) at the start |
| `AUDIO OFF` | no sound from any program |
| `TAB 2` | the distance of tab stops: 2, 4 or 8 |
| `DEFAULT COLOURS YELLOW, BLUE` | the colours every program begins with |
| `AUTOSCALE OFF` | shows the window of a simulated machine at its real size |
| `DEFAULT MODE 1` | the screen mode a machine begins with, only at the prompt and with `-s` |
| `F5 "RUN" + CHR$(13)` | what a function key types, `F1` to `F12` |
| `TCP SERVER PORT 8080` | where a [web server](web-server.md) listens |
| `SCREEN KEYBOARD 40` | a keyboard in the window for a touch screen, 40 percent of its height |
| `EDIT FONT LARGE` | the size of the editor's letters when it runs in a window |
| `CONTINUATION LINES ON` | a line that ends in ` _` goes on in the next one |

## Options until you quit

| Option | What it does |
| --- | --- |
| `PROFILING ON` | how long each part of a program took |
| `ANGLE DEGREES` | `SIN` and the others take degrees. `ANGLE RADIANS` is the usual way |
| `BREAK 0` | `Ctrl-C` goes to the program and stops none any more. `BREAK 3` brings it back |

## Options for one program

They stand at its top and end with it.

| Option | What it does |
| --- | --- |
| `EXPLICIT` | every variable needs a `DIM`, which finds typing mistakes |
| `DEFAULT INTEGER` | numbers without a sign are whole numbers |
| `BASE 1` | arrays begin at 1 |
| `ESCAPE` | `"\n"` in a text is a new line |
| `MILLISECONDS ON` | `TIME$` with milliseconds |
| `Y_AXIS UP` | y counts from the bottom |
| `ERROR CONTINUE` | goes on after an error with a file |
| `CODEPAGE CMM2` | the right signs for box drawings of a Colour Maximite 2 |
| `SIMULATE "CMM2"` | runs as another machine. `-s` on the command line is better, because it holds from the first line |
| `LOGGING ON` | writes errors to `log.txt` |

## Several sets

`OPTION SAVE "work"` writes your changes to a file, and `OPTION LOAD "work"` reads them back. That also takes them to another computer.
