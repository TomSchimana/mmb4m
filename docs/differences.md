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
- The GUI controls need no `OPTION MAXCTRLS`; it is accepted. `CTRLVAL()` keeps all digits of a number. The controls are pressed with the mouse or on a touch screen.
- The mouse is always there and needs no `OPEN`. The drawn pointer is not part of the picture: `PIXEL()` and `SAVE IMAGE` do not see it.
- `PLAY OPL` plays a DRO file of version 0.1 on the chip the file names.
- A pixel has 32 bits here in every mode. `PEEK`, `POKE`, `MEMORY`, `LOAD DATA` and `SAVE DATA` translate at the addresses `MM.INFO(WRITEBUFF)` and `MM.INFO(PAGE ADDRESS n)` give, so a program sees the bits of its mode.
- `GETSCANLINE`, `FRAMEBUFFER WAIT` and copies with `B` go by a clock of 60 frames a second, not by the display.
- `RESOLUTION` changes to every size at once, where a PicoMite can ask for `OPTION RESOLUTION` and a restart. `OPTION PICOMITE VGA` knows 640 by 480 only.
- `COPY A2B` and `COPY B2A` copy a file like `COPY`. A name without a drive is one in the current folder.
- `NN` runs models with 8-bit whole numbers, as on the Colour Maximite 2.

## Drives and file names

`A:/`, `B:/` and `C:/` are folders `A`, `B` and `C` in MMBasic's directory, see [Running MMB4M](running.md). `..` does not lead out of them. A drive in front of a full path in your own folder or in `/tmp`, such as `"A:" + CWD$`, still means that path, because programs for MMBasic for Linux write it that way. With `-s`, `CWD$`, `MM.INFO$(DIRECTORY)` and `FILES` name the drives as the machine does, `A:/games`. `DRIVE` does not change the folder you are in.

A Mac's disk does not tell upper from lower case in a file name, and neither do the machines. Linux does. There, with `-s`, a file that is not found as written is looked for in the other case. If two names differ only in case, the one spelled as in your program comes first.

After `OPTION ERROR CONTINUE`, as on the Colour Maximite 2, a program goes on after a file error and finds it in `MM.ERRNO` and `MM.ERRMSG$`. Every file command clears both first. Other errors still stop the program.

## Programs are files

The current program is a file on disk, and `EDIT` edits that file, see [Editing programs](editor.md). `SAVE "copy.bas"` writes a copy of it. Inside a running program `LOAD` needs `,R`, which loads another program and runs it.

The slots of `FLASH SAVE`, `FLASH RUN` and `FLASH DISK LOAD` are files in MMBasic's directory, see [Running MMB4M](running.md). `FLASH LOAD n` takes a copy of the slot: `EDIT` then changes the copy, and `FLASH OVERWRITE n` puts it back. The slots of `RAM SAVE` are empty again when you quit MMBasic. `FLASH LOAD IMAGE` and `FLASH DISK LOAD` count on: slots 4 to 8 are the RAM slots 1 to 5.

## Hardware

A Mac has no pins. `SETPIN`, `PIN` and `PULSE` stop with `Not supported on this platform`, and so do the commands for buses, sensors, LEDs and displays, such as `I2C`, `SPI` or `WS2812`, see [Compatibility](compatibility.md).

`WEB` uses the network your computer has, see [The network](network.md). `CPU RESTART` starts MMBasic afresh, not the computer, and so does `WATCHDOG` when your program stops answering. `CPU SLEEP` waits. `RTC`, which needs `-s` and a PicoMite, is the computer's clock.

Game controllers connected to the Mac are read with `DEVICE GAMEPAD` instead of the PicoMite's `GAMEPAD`, see [What MMB4M adds](commands.md).

`CSUB` and `CFUNCTION` blocks load and are skipped. They hold machine code for the processor of the device they were written for, so calling one stops the program with `Not supported on this platform`.

## Serial ports

MMBasic offers rates up to 4000000 baud. macOS defines nothing above 230400, so a higher rate fails rather than running slowly. Ports are named `/dev/cu.*`, which `ls /dev/cu.*` lists, and on Linux `/dev/ttyUSB0` or `/dev/ttyACM0`. Serial ports have not been tried on a Mac yet.

A GPS receiver with USB is such a port:

```basic
OPEN "/dev/cu.usbmodem101: 9600" AS GPS
DO WHILE NOT GPS(VALID) : PAUSE 100 : LOOP
PRINT GPS(LATITUDE), GPS(LONGITUDE), GPS(TIME)
```

`GPS(TIME)` and `GPS(DATE)` are in your computer's time zone. `STAR` finds a planet or a star at the receiver's place, as `ASTRO` does at one you give.

## Printing

`OPEN "LPT1:"` opens your computer's standard printer. `CLOSE` prints what you have written, and without `CLOSE` nothing is printed.

```basic
OPEN "LPT1:-n 2" FOR OUTPUT AS #1
PRINT #1, "Two copies of this"
CLOSE #1
```

What follows the colon goes to the system's `lp`: `-d` and a name for another printer, `-t` for a title. Put a title with spaces in single quotes, `"LPT1:-t 'My list'"`. `man lp` shows the rest. The options of the PicoMite's printer app don't work here.

If `lp` fails, `CLOSE` says why, and in which file your text still is.

## Timing

macOS is not a real-time system, so `PAUSE`, `SETTICK` and anything else on the clock vary more than on a microcontroller. A program tuned to the frame timing of a Colour Maximite 2 will not keep the same rhythm. `SETTICK FAST` leaves out the ticks its routine was too slow for.

`DATE$ =` and `TIME$ =` set the date and time MMBasic uses until you quit it. The Mac's clock does not change.

## GitHub

`GIT` works as on the Colour Maximite 2 and needs no `OPTION WIFI`. The access token, needed for `GIT PUSH` and for private repositories, is the first line of a file `git-token` in MMBasic's directory, see [Running MMB4M](running.md). Make the file readable for you alone:

```sh
chmod 600 ~/.config/mmbasic/git-token
```

Files keep the line endings they have in the repository.

## Threads and databases

`THREAD START` takes the numbers 1 to 16. It accepts `SIZE`, `LOCALS` and `NEST`, and `THREAD SIZE` too, but every thread has as much room as the main program, so they change nothing.

`SQL OPEN` takes any path, and `":memory:"` for a database that is never written. The two sizes a board needs after the file name change nothing. On Linux the SQLite library must be installed (`libsqlite3-0` on Debian and Ubuntu).
