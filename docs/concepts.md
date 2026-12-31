# The words used here

Learn the eight words these pages use, and every other page reads faster.

![Your program is a file. MMBasic reads it and writes to the terminal, draws into windows and plays sound. With -s it behaves as another machine](images/concepts.webp)

## Program

A text file that ends in `.bas`. MMBasic reads it from the disk each time you `RUN`, `LIST` or `EDIT` it. There is no hidden copy, so you can change the file with any editor and run it at once.

## Prompt

The `>` that waits for you after `mmbasic` without a program. A line typed there runs at once, and a calculation prints its result:

```text
> 19 * 1.19
 22.61
> + 5
 27.61
```

The variables of your last program are still there, so `PRINT total` shows what it had.

## Terminal

The window of your shell. `PRINT`, `INPUT` and error messages go there, also when the program has opened a window of its own.

## Window

What `GRAPHICS WINDOW` opens. `CIRCLE`, `TEXT`, `SPRITE` and every other drawing command go into it. A program can have several.

## Surface

Anything you can draw on. A window is a surface you see, a **buffer** is one you do not see, and a **sprite** is a small one that moves. `GRAPHICS WRITE` chooses which of them the drawing commands use.

## Machine

A computer MMBasic runs on, such as the Colour Maximite 2 or a PicoMite. `mmbasic -s CMM2 game.bas` makes MMB4M behave as that machine, with its screen modes. This is called simulating.

## Option

A setting, such as `OPTION EDITOR VIM`. Some options belong to a program and some are kept for every start. [Options](options.md) says which.

## MMBasic's folder

The folder `~/.config/mmbasic`, where your options, the lines you typed and the drives `A:/`, `B:/` and `C:/` are kept. [Files and folders of MMBasic](your-files.md) lists all of it.
