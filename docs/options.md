[← Documentation](README.md)

# Options

Most of `OPTION` behaves as the PicoMite manual says. These are the ones that matter here.

## What you see

`OPTION CODEPAGE` decides how bytes 128 to 255 are printed. A terminal is Unicode and a Colour Maximite 2 screen is not, so a CMM2 program drawing boxes prints the wrong characters until this is set. `CMM2` maps them as closely as the CMM2 font allows. The others are `CP437`, `CP1252`, `MMB4L` and `NONE`.

`OPTION TAB` sets the distance of the tab stops, 4 by default. `LINE INPUT #` turns a tab it reads from a file into spaces up to the next stop, as the PicoMite and MMBasic for Windows do with a fixed 4. `INPUT$()` returns a file's tabs as they are.

`OPTION AUTOSCALE OFF` stops a simulated device's window being scaled up to fill the display. It is on by default.

## What runs

`OPTION SIMULATE` switches the whole command set to another MMBasic device. Give it on the command line with `-s`, see [Colour Maximite 2 programs](cmm2.md) and [PicoMite programs](picomite.md).

`OPTION EDITOR` picks what `EDIT` opens, see [editing programs](editor.md).

`OPTION AUTORUN ON` runs `AUTORUN.BAS` from MMBasic's directory (see [Running MMB4M](running.md)) whenever you start `mmbasic` without a program, as a Colour Maximite 2 does when it is switched on. `OPTION AUTORUN OFF` stops it. A flash slot's number, which a PicoMite takes in its place, answers `Not supported on this platform`.

`OPTION ERROR CONTINUE` lets a program go on after a file error, see [Differences](differences.md). `OPTION ERROR ABORT` is the usual way.

`OPTION AUDIO OFF` silences everything. Audio interrupts stop firing with it. `OPTION AUDIO` with pins answers `Not supported on this platform`. `MM.INFO(OPTION AUDIO)` answers `DAC` under `-s CMM2`, `PWM` under the PicoMite devices and 0 or 1 otherwise.

`OPTION DEFAULT COLOURS fc [, bc]` sets the colours every program starts in, by name. `OPTION LOGGING ON` writes each error message to `log.txt` until the program ends. `OPTION CRLF CR`, `LF` or `CRLF` sets what Enter gives a program reading `INKEY$`, see [Colour Maximite 2 programs](cmm2.md) and [PicoMite programs](picomite.md).

`OPTION TCP SERVER PORT` and `OPTION UDP SERVER PORT` set where a program listens, see [The network](network.md). 0 stops it. `OPTION WEB MESSAGES OFF` keeps `WEB` from printing until the program ends.

## Faster programs

`OPTION COMPILE ON` translates each statement the first time it runs, and from then on the translation runs. Loops and calculations gain most, drawing and `PRINT` little. It counts from the next `RUN` and is kept.

```basic
OPTION COMPILE ON
RUN
PRINT MM.INFO$(COMPILE)
```

A program gives the same results either way. `OPTION COMPILE SHADOW` runs both ways and compares them, which is slow. `OPTION COMPILE OFF` switches it off.

## Screen and keyboard

`OPTION SCREEN KEYBOARD n` sets up a keyboard at the bottom of the window, `n` percent of its height, for the mouse or a touch screen. A program shows it with `KEYBOARD ON` and hides it with `KEYBOARD OFF`.

`OPTION EDIT FONT SMALL`, `NORMAL`, `MEDIUM`, `LARGE` or `VERY LARGE` sets the font of the editor when it runs in the window.

`OPTION LEGACY ON` gives a program for the first Colour Maximite its `LINE`, `PIXEL`, `CIRCLE` and the colours 0 to 7. It lasts until the program ends.

## Version 8 options that change nothing here

`OPTION TIMEZONE`, `OPTION KEYBOARD`, `NOCHECK`, `SYMBOLS` and `LOCAL VARIABLES` are accepted and have no effect. `MM.INFO(OPTION KEYBOARD)` names the layout you set. `OPTION PLATFORM name$` sets what `MM.INFO(PLATFORM)` answers for the device you are running as.

## Keeping them

Some options are kept. `OPTION EDITOR`, `OPTION AUDIO`, `OPTION AUTOSCALE`, `OPTION TAB`, `OPTION CONTINUATION LINES`, `OPTION AUTORUN`, `OPTION DEFAULT COLOURS`, `OPTION DEFAULT MODE`, `OPTION TIMEZONE`, `OPTION TCP SERVER PORT`, `OPTION UDP SERVER PORT`, `OPTION KEYBOARD`, `OPTION PLATFORM`, `OPTION COMPILE`, `OPTION SCREEN KEYBOARD`, `OPTION EDIT FONT`, the function keys and a few more are written to `mmbasic.options` in MMBasic's directory (see [Running MMB4M](running.md)) the moment you set them and hold for every later start. `OPTION CODEPAGE`, `OPTION SIMULATE` and `OPTION PROFILING` last until you quit. `OPTION ESCAPE` and `OPTION MILLISECONDS` belong to the program that sets them and are cleared by the next `RUN`.

```basic
OPTION LIST
OPTION RESET EDITOR
OPTION RESET ALL
OPTION SAVE "myoptions"
OPTION LOAD "myoptions"
```

`OPTION SAVE` writes the kept options you changed into a file of your own, and `OPTION LOAD` reads it back. `OPTION RESET` needs an option name or `ALL`.
