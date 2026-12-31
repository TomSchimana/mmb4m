# The editor

Write a program in the terminal, run it with one key, and land on the line where it stopped.

```basic
EDIT "hello.bas"
```

A file that does not exist is made when you save. Write its name with `.bas`. `EDIT` alone opens the current program, the one you loaded or ran last.

![The editor with a short program in several colours, and the list of its keys at the bottom](images/editor.webp)

## The keys

| Key | What it does |
| --- | --- |
| **F1** | saves and leaves |
| **F2** | saves and runs |
| **Esc** | leaves without saving |
| **F3** | finds a text, `Shift-F3` or `F6` finds the next |
| **F7** | replaces what `F3` has found, `F6` and `F8` go on with the next |
| **F4** | begins to mark, then the arrows |
| **F5** | pastes |
| **F9** | reads a file in at the cursor |
| **F10** | writes the marked part or the clipboard to a file |
| **F12** | indents the whole program |

While something is marked, `F4` cuts it, `F5` copies it and `Del` removes it.

A key that does not arrive is probably taken by your terminal or your desktop. On a Mac hold `fn` with the function keys, or turn them on in **System Settings → Keyboard**.

## Paste from elsewhere

Text from a browser or another program goes in with the terminal's own paste, `Cmd-V` or `Ctrl-Shift-V`. It arrives in one piece with its indents and line breaks.

## Write, run, repair

1. `EDIT "hello.bas"`
2. Write, then press **F2**.
3. When the program stops with an error, type `EDIT`. The cursor is on that line.

If the error is in an included file, `EDIT` opens that one. `EDIT CURRENT` opens the main program.

## The program is the file

There is no copy in memory. `LIST`, `EDIT` and `RUN` read the file each time, so a change made in another window counts at once. `SAVE "other.bas"` writes a copy under another name.

When you save over a file, the old version stays beside it as `hello.bas.bak`.

A PicoMite is different there, it keeps the program in its own memory. A Colour Maximite 2 works as here.

Rather use an editor you know? [Your own editor](your-own-editor.md) sets it up.
