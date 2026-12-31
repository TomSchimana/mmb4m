# Run programs and use the prompt

Start a program from your shell, or work at MMBasic's prompt and try things out line by line.

```sh
mmbasic hello.bas
```

That runs the program and returns to the shell. You may leave out `.bas`. Without a file name MMBasic opens its prompt.

[![A session at the prompt: a calculation, a file list, and a program that runs](images/running.webp)](recordings/running.cast)

## From the shell

| Type | What happens |
| --- | --- |
| `mmbasic` | the prompt |
| `mmbasic game.bas` | runs the program and ends |
| `mmbasic -i game.bas` | runs it and stays at the prompt |
| `mmbasic report.bas May 2026` | runs the program and ends, with `May 2026` in `MM.CMDLINE$` |
| `mmbasic -d ~/basic` | starts in that folder |
| `mmbasic -s CMM2 game.bas` | runs as a [Colour Maximite 2](cmm2.md) |
| `mmbasic --status` | shows your options, the editor and the folder in use |
| `mmbasic --help tips` | one of several help topics |

A name with a space goes in quotes, `mmbasic "my game.bas"`.

## At the prompt

| Type | What happens |
| --- | --- |
| `RUN "game.bas"` | loads and runs a program, `RUN` alone runs it again |
| `EDIT "game.bas"` | opens the [editor](editor.md) |
| `LIST` | shows the program page by page |
| `FILES` | lists the folder, `FILES "*.bas"` only programs |
| `CHDIR "games"` | goes to another folder |
| `3 * 4` | calculates, and `+ 5` goes on from there |
| `!ls` | runs a command of the shell |
| `LIST VARIABLES` | names and types of the variables of the last program |
| `NEW` | forgets program and variables |
| `QUIT` | leaves MMBasic |

**Tab** completes a file name. The **arrow keys** bring back what you typed before, also from earlier sessions.

`Ctrl-C` stops a running program and gives you the prompt back. It does not leave MMBasic.

## Look at a stopped program

After a stop the variables are still there. `PRINT score` shows one, and you can set it to something else. When you stopped the program with `Ctrl-C`, `CONTINUE` lets it go on.

## Keys of your own

A function key can type for you:

```basic
OPTION F5 "FILES" + CHR$(13)
```

`CHR$(13)` is Enter. The key is kept for the next start.

## The file manager

`FM` shows two panels with folders. Open, run, edit, copy, move, rename and delete from there, with the keys it lists at the bottom. Before it replaces a file it asks.

![The file manager with two lists of files side by side](images/file-manager.webp)

`Tab` changes the panel, `Enter` opens a folder or runs a program, and `Esc` leaves.

## Look something up

`HELP PRINT` shows the entry of a command from the PicoMite's reference. You add that file once: download [help.txt](https://github.com/UKTailwind/PicoMite/blob/main/docs/help.txt) and put it into [MMBasic's folder](your-files.md).
