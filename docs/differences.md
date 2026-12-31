# Differences

What works differently here from a PicoMite or a Colour Maximite 2, and what a computer cannot do.

Most programs run as they are. When one does not, the reason is usually on this page.

## Screen

- **Windows.** A program opens its own window with `GRAPHICS WINDOW`, see [Windows and surfaces](graphics.md). `MODE`, `PAGE` and `FRAMEBUFFER` work when you [start as the machine](compatibility.md#what-belongs-to-one-machine) they belong to.
- **`PRINT`** writes to the terminal. With `-s` it writes on the screen of the machine as well. In a window of your own use `TEXT`, or `OPTION CONSOLE BOTH`.
- **`MAP` and `TILE`** change what the screen shows. `PIXEL()` and `SAVE IMAGE` see the colours that were drawn.
- **Pixels** have 32 bits in every mode. `PEEK` and `POKE` on a page translate, so that a program sees the bits of its mode.
- **`FRAMEBUFFER WAIT`** and `GETSCANLINE` follow a clock of 60 pictures a second, not the display.
- **The mouse** is always there and needs no `OPEN`. Its drawn pointer is not in the picture.
- **Controls** need no `OPTION MAXCTRLS`.

## Drives and file names

`A:/`, `B:/` and `C:/` are folders in [MMBasic's folder](your-files.md), and `..` does not lead out of them.

A Mac does not tell upper from lower case in file names, and neither do the machines. Linux does. There, a program started with `-s` finds a file that is written in the other case. If two names differ only in case, the one spelled as in the program wins.

## Programs

- The current program is a file on disk, and [`EDIT`](editor.md#the-program-is-the-file) edits that file.
- `LOAD` inside a running program needs `,R`, which loads another one and runs it.
- The slots of `FLASH` are files in MMBasic's folder. Those of `RAM` are empty again when you quit.
- `FLASH LOAD n` takes a copy of a slot. `FLASH OVERWRITE n` writes it back.
- `ERASE`, `REDIM`, `SAVE CONTEXT CLEAR` and `LOAD CONTEXT` work in a `FUNCTION`, except for a variable the calling line is still using.

## Hardware

A computer has no pins. `SETPIN`, `PIN` and `PULSE` stop with `Not supported on this platform`. So do the commands for buses, sensors, LEDs and displays, such as `I2C`, `SPI` or `WS2812`.

`CSUB` and `CFUNCTION` hold code for the processor of the machine. They load, and calling one stops with the same message.

`CPU RESTART` and `WATCHDOG` start MMBasic and `AUTORUN.BAS` again, not the computer. A program you started from the shell [ends](start-by-itself.md#start-again-when-it-hangs). `CPU SLEEP` waits.

[Controllers](controllers.md) are read with `DEVICE GAMEPAD`, where a PicoMite has `GAMEPAD`.

## Printing

`LPT1:` is the printer your computer uses, and the options behind the colon are those of `lp`. The options of the PicoMite's printer app do not work here. See [Printers](printing-and-serial.md#print).

## Timing

macOS and Linux do many things at once, so `PAUSE` and `SETTICK` vary by a millisecond or more. A program tuned to the exact picture rate of a machine keeps another rhythm. `SETTICK FAST` leaves out ticks its routine was too slow for.

`DATE$ =` and `TIME$ =` set the clock MMBasic uses until you quit. The computer's own clock stays as it is.

## Network, threads and databases

- `WEB` uses the [network of your computer](network.md#what-is-different-here).
- `THREAD` takes the numbers 1 to 16. A size is accepted and changes nothing, since every thread has the room of the main program.
- `SQL OPEN` takes any path, and `":memory:"` for a database that is never written.
- `NN` runs models with 8-bit whole numbers, as on the Colour Maximite 2.
