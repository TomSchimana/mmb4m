# Tips

Learn the small things that save time, each with a line you can try at once.

## At the prompt

- **Calculate.** `3 * 4`, then `+ 5` goes on with the result.
- **Tab** completes a file name, the up arrow brings back a line.
- **`!`** runs a shell command, `!open .` or `!xdg-open .` shows the folder in your file manager.
- **A function key** runs what you type often: `OPTION F6 "RUN" + CHR$(13)`.
- **Look afterwards.** When a program has ended, `PRINT score` still shows a value, and `LIST VARIABLES` the names and types.

## While you write

- **`OPTION EXPLICIT`** in the first line finds every typing mistake in a name.
- **F12** in the editor indents the whole program.
- **Two windows.** Edit in one, run in the other. `RUN` always takes the file as it is saved.
- **`FORMAT$(x, "%.2f")`** prints two decimals, `STR$(n, 3, 0, "0")` leading zeros.
- **`CHOICE(a > b, "more", "less")`** saves an `IF` with four lines.
- **`INC x, 5`** and `INC t$, "text"` add in place.

## In a window

- **A buffer** stops flickering: draw there, then `GRAPHICS COPY 1 TO 0`.
- **A scale** makes small pictures large: `GRAPHICS WINDOW 0, 320, 240, , , "", 3`.
- **`-1`** as the background of `TEXT` leaves what is behind it.
- **`SAVE PNG "a.png"`** while the program runs keeps a picture for later.
- **Arrays** in `BOX`, `LINE` or `PIXEL` draw hundreds of shapes with one command.

## For speed

- **`OPTION COMPILE ON`** once at the prompt, and loops take half the time.
- **`MATH`** with a whole array is more than fifty times faster than a loop.
- **`TIMER = 0`** before and `PRINT TIMER` after shows what a part costs.

## With other programs

- **Pipes.** `mmbasic list.bas | sort` sorts what your program prints.
- **A database** in place of a file: [`SQL`](databases.md) finds and sorts for you.
- **JSON** from the web in one line: `JSON$(a%(), "main.temp")`.
- **`END 1`** tells the shell that something went wrong.

## Before you ask

`mmbasic --status` shows version, folder and options in one go. Add it when you [report a problem](known-issues.md#report-a-problem).
