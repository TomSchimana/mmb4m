# Colour Maximite 2 programs

Run games and programs for the Colour Maximite 2 on your computer, with their screen modes and pages.

```sh
mmbasic -s CMM2 game.bas
```

`-s` makes MMBasic run as that machine from the first line. The window grows as large as your display allows, and `OPTION AUTOSCALE OFF` stops that.

```basic
MODE 1, 8
FOR i = 0 TO 11
  BOX 40 + i * 60, 100, 52, 300, 1, RGB(WHITE), RGB(i * 21, 80, 255 - i * 21)
NEXT
TEXT 400, 470, "MODE 1, 8", "CM", 3, 1, RGB(WHITE)
```

![Twelve upright bars from blue to red in a window of 800 by 600 pixels](images/cmm2.webp)

## What comes back

- **Screen.** `MODE` in every size and depth, `PAGE`, `FRAMEBUFFER` and `MAP`. `PRINT` writes on the screen and in the terminal.
- **Controllers.** A controller on USB appears as a Wii Classic or a Nunchuk, for `CONTROLLER`, `CLASSIC()` and `NUNCHUK()`. The first is I2C3, the second I2C1, the third I2C2.
- **Name.** `MM.DEVICE$` is the machine's, so programs that ask are content.
- **Keys.** Enter gives `CHR$(13)` and `CHR$(10)`. `OPTION CRLF` changes it.
- **Pointer.** The first `GUI` command shows the drawn mouse pointer.

`OPTION DEFAULT MODE 1, 16` at the prompt sets the mode every program begins with.

With a Nunchuk the left stick or the d-pad is its stick, A is Z and B is C.

## What to change

| In the program | Do this |
| --- | --- |
| boxes made of `CHR$(200)` and others | put `OPTION CODEPAGE CMM2` at the top of the program |
| `CSUB` | cannot run, it is code for the machine's processor |
| pins, `CAN`, `DAC` | stop with an error, see [Compatibility](compatibility.md#hardware-is-known-but-not-there) |

## Works without -s as well

`DRAW3D`, `TURTLE`, `MATH`, `>>>`, `MM.POS`, a `SUB MM.PROMPT` for a prompt of your own, and every sound of `PLAY`.

[A program for the Colour Maximite 2](example-cmm2.md) shows a whole one. [Moving programs](moving-programs.md) brings yours over.
