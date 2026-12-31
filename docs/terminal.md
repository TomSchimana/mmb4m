# Colours and panels in the terminal

Write in colour, put text where you want it, and divide the terminal into panels.

[![Two panels in a terminal. The upper one lists steps, every fifth in green, and the lower one shows a bar that fills](images/terminal.webp)](recordings/terminal.cast)

## Colour and place

```basic
CONSOLE FOREGROUND BRIGHT YELLOW
PRINT "warning"
CONSOLE RESET
PRINT "normal"
```

The colours are `BLACK`, `RED`, `GREEN`, `YELLOW`, `BLUE`, `PURPLE`, `CYAN` and `WHITE`, each also with `BRIGHT` before it. `CONSOLE BACKGROUND` sets what is behind the text and `CONSOLE INVERSE ON` swaps the two.

```basic
DIM INTEGER wide, high
CONSOLE CLEAR
CONSOLE GETSIZE wide, high
CONSOLE SETCURSOR 10, 5
PRINT "column 10, row 5"
PRINT @C(0, 8) "row 8"
```

| Command | What it does |
| --- | --- |
| `CONSOLE CLEAR` | empties the terminal |
| `CONSOLE GETSIZE w, h` | its size in characters |
| `CONSOLE SETCURSOR x, y` | goes to a place, counted from 0 |
| `CONSOLE HIDECURSOR`, `SHOWCURSOR` | the blinking cursor |
| `CONSOLE BELL` | a signal |
| `CONSOLE SETTITLE "Backup"` | the title of the terminal window |

`PRINT @C(x, y)` goes to a place and prints in one step. In `PRINT @(x, y)` the numbers count pixels of a letter that is 8 wide and 12 high, as programs for the machines expect.

## Panels

`FRAME` draws boxes and keeps the text in each of them:

```basic title="panels.bas"
FRAME CREATE
FRAME BOX 0, 0, 78, 20, 1, 2, RGB(CYAN)
FRAME TITLE 1, " Messages ", RGB(YELLOW)
FRAME TITLE 2, " Progress ", RGB(YELLOW)
FOR i = 1 TO 30
  FRAME PRINT 1, "Step" + STR$(i) + CHR$(10), CHOICE(i MOD 5, RGB(WHITE), RGB(GREEN)), WRAP
  FRAME CLS 2
  FRAME PRINT 2, STRING$(i * 2, "#") + STR$(CINT(i / 0.3)) + " %"
  FRAME WRITE
  PAUSE 300
NEXT
FRAME CLOSE
```

1. `FRAME CREATE` takes the whole terminal, or the window if one is chosen.
2. `FRAME BOX x, y, w, h, columns, rows` makes a grid. Each field is a panel, counted from 1.
3. `FRAME PRINT` writes into a panel. With `WRAP` a full panel scrolls.
4. Nothing shows until `FRAME WRITE`, which then draws only what has changed.

`FRAME OVERLAY 10, 30, 6` makes a panel of its own that `FRAME SHOW` lays over the others, for a question or a menu.

## Characters beyond ASCII

A terminal shows umlauts, line drawings and emoji. `PRINT "Grüße"` works as it stands. For a program from a Colour Maximite 2 that draws boxes with `CHR$(200)`, `OPTION CODEPAGE CMM2` turns them into the right signs.
