[← Documentation](README.md)

# Differences

Most MMBasic programs run on a Mac as they are. This page lists what works differently and what a Mac cannot do. How large a program can get is on [Limits](limits.md), and defects of this version are on [Known problems](known-issues.md).

## Windows instead of a screen

A Mac has no screen modes. A program opens its own window with `GRAPHICS WINDOW` and draws into it, see [Graphics](graphics.md). `MODE`, `PAGE` and `FRAMEBUFFER` answer `Unsupported on current device/platform`. Started as a Colour Maximite 2 all three come back, and started as a PicoMite, `MODE` and `FRAMEBUFFER` do. See [Colour Maximite 2 programs](cmm2.md) and [PicoMite programs](picomite.md).

`PRINT` always writes to the terminal, even with a window open and while simulating another device. `TEXT` draws text into the window.

Sound and colour go through SDL, so they are close to the real devices but not identical.

## Version 8 commands

- `MAP` and `TILE` change what the screen shows. `PIXEL()` and `SAVE IMAGE` see the colours that were drawn. Text does not colour the tiles under it, and `CLS` forgets the tiles' colours. `TILE` is not there in the Colour Maximite 2's 1-bit mode.
- The Colour Maximite 2's `FRAMEBUFFER` does not stop `MODE` from changing the colour depth.
- `FRAME` leaves the terminal's size as it is.
- `DRAW3D` removes hidden lines at any distance, and `OPTION Y_AXIS UP` leaves its picture where it is.
- The turtle's cursor does not erase lines.

## Programs are files

The current program is a file on disk, and `EDIT` edits that file, see [Editing programs](editor.md). `SAVE "copy.bas"` writes a copy of it. Inside a running program `LOAD` needs `,R`, which loads another program and runs it.

The slots of `FLASH SAVE`, `FLASH RUN` and `FLASH DISK LOAD` are files in MMBasic's directory, see [Running MMB4M](running.md). `FLASH LOAD n` takes a copy of the slot: `EDIT` then changes the copy, and `FLASH OVERWRITE n` puts it back. The slots of `RAM SAVE` are empty again when you quit MMBasic. `FLASH LOAD IMAGE` and `FLASH DISK LOAD` count on: slots 4 to 8 are the RAM slots 1 to 5.

## Hardware

A Mac has no pins. `SETPIN`, `PIN` and `PULSE` stop with `Not supported on this platform`, and so do the commands for buses, sensors, LEDs and displays, such as `I2C`, `SPI` or `WS2812`, see [Compatibility](compatibility.md).

Game controllers connected to the Mac are read with `DEVICE GAMEPAD` instead of the PicoMite's `GAMEPAD`, see [What MMB4M adds](commands.md).

`CSUB` and `CFUNCTION` blocks load and are skipped. They hold machine code for the processor of the device they were written for, so calling one stops the program with `Not supported on this platform`.

## Serial ports

MMBasic offers rates up to 4000000 baud. macOS defines nothing above 230400, so a higher rate fails rather than running slowly. Ports are named `/dev/cu.*`, which `ls /dev/cu.*` lists. Serial ports have not been tried on a Mac yet.

## Timing

macOS is not a real-time system, so `PAUSE`, `SETTICK` and anything else on the clock vary more than on a microcontroller. A program tuned to the frame timing of a Colour Maximite 2 will not keep the same rhythm. `SETTICK FAST` does not exist here.

`DATE$ =` and `TIME$ =` set the date and time MMBasic uses until you quit it. The Mac's clock does not change.

## Threads and databases

`THREAD START` takes the numbers 1 to 16. It accepts `SIZE`, `LOCALS` and `NEST`, and `THREAD SIZE` too, but every thread has as much room as the main program, so they change nothing.

`SQL OPEN` takes any path, and `":memory:"` for a database that is never written. The two sizes a board needs after the file name change nothing. On Linux the SQLite library must be installed (`libsqlite3-0` on Debian and Ubuntu).
