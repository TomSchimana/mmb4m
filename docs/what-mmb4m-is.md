# What MMB4M is

MMB4M runs MMBasic, the BASIC of the PicoMite and the Colour Maximite 2, on your Mac or your Linux computer.

| Your computer | What you get |
| --- | --- |
| **Mac** with Apple Silicon or Intel | [Homebrew](install.md#on-a-mac) or a download |
| **Linux** on Intel, AMD or 64-bit ARM | [a download](install.md#on-linux) |

It is the same program on both, with the same commands.

This is a complete program. It opens a window, draws a clock face and leaves it there until you press a key:

```basic
GRAPHICS WINDOW 0, 640, 480
GRAPHICS WRITE 0
CIRCLE 320, 240, 200, 4, 1, RGB(YELLOW), RGB(BLUE)
FOR hour = 1 TO 12
  TEXT 320 + 170 * SIN(RAD(hour * 30)), 240 - 170 * COS(RAD(hour * 30)), STR$(hour), "CM", 4, 2, RGB(WHITE), -1
NEXT
DO : PAUSE 10 : LOOP UNTIL INKEY$ <> ""
```

![A yellow ring on a black ground, filled with blue, with the hours 1 to 12 around its edge](images/what-mmb4m-is.webp)

There is no project to set up and nothing to compile. You write lines, press `F2` and see what they do.

## What you can do with it

- **Learn to program.** `PRINT "Hello"` is a whole program, and every mistake is reported with its line.
- **Draw and play.** Windows, sprites, images, 3D bodies, sound, MIDI and speech are commands of the language.
- **Write tools for the terminal.** A program takes arguments, reads files, runs shell commands and returns an exit code.
- **Use the network and databases.** A web server, a web client, MQTT, SQLite, JSON and CSV are part of the language.
- **Run programs for the machines.** Most programs for a PicoMite or a Colour Maximite 2 run, and those that use its screen run with `-s`.

## What it is not

- **It has no pins.** Commands for I2C, SPI, sensors and displays are recognised and stop with an error.
- **It is not a copy of a machine.** It runs MMBasic, not the firmware, so programs that contain machine code do not run it.
- **It is not an official release.** MMBasic is the work of Geoff Graham and Peter Mather. Thomas Hugo Williams brought it to Linux as [MMBasic for Linux](https://github.com/thwill1000/mmb4l), and MMB4M builds on that.

## Mac and Linux

A program written on one runs on the other. A few things differ:

| What | On a Mac | On Linux |
| --- | --- | --- |
| `MM.DEVICE$` | `MMB4M` | `MMB4L` |
| Names of files | `Data` and `data` are the same | they are two files |
| Serial ports | `/dev/cu.*` | `/dev/ttyUSB0` and others |
| `SQL`, `GIT`, `https` | nothing to install | need [two libraries](install.md#on-linux) most systems have |

[Install it](install.md), then write [your first program](first-program.md).
