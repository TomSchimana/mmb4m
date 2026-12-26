[← Documentation](README.md)

# PicoMite programs

Most of the PicoMite's language works in every mode. Commands such as `DO UNTIL`, `TRIM$` or the `ARRAY` commands need nothing special. What a PicoMite program needs `-s` for is the screen and the graphics that belong to the device.

```sh
mmbasic -s PicoMiteVGA prog.bas
```

The devices are `PicoMiteVGA`, `PicoMiteHDMI`, `PicoMiteVGAUSB`, `PicoCalc` and `GameMite`, see [Running MMB4M](running.md). Give the device on the command line rather than with `OPTION SIMULATE` inside the program, so the program runs as that device from its first line.

## What comes back

`MODE`, which opens a window: `MODE 1` gives 640 by 480. A pixel can have any colour in it, where the device has two, coloured by `TILE`. The drawing commands, `FRAMEBUFFER`, `MAP`, `TILE`, `PLAY`, `KEYDOWN` and `WII`. `PicoMiteHDMI` also has `RESOLUTION` with all of the PicoMite's sizes: 640x480, 720x400, 720x576, 800x480, 800x600, 848x480, 1024x600, 1024x768 and 1280x720. `MODE` then gives the modes of that size. On `PicoMiteVGA` and `PicoMiteHDMI`, `OPTION DEFAULT MODE n` sets the mode every program starts in as that device, and is kept; each device keeps its own.

The commands only a PicoMite has, such as `LCD`, `PIO` or `KEYPAD`, are commands in these modes only; elsewhere their names are free for variables, see [Compatibility](compatibility.md).

`MM.DEVICE$` and `MM.INFO$(DEVICE)` report the simulated device, which is what most programs check. `MM.INFO$(DEVICE X)` still reports the real one. `PicoCalc` reports `PicoMite` as the device and `PicoCalc` as the platform. `OPTION PLATFORM name$` sets the platform's name for the device you are running as.

Enter gives a program reading `INKEY$` a `CHR$(13)`. `OPTION CRLF` changes it.

## What does not

`PAGE`, which a PicoMite does not have either. A program that uses it was written for a Colour Maximite 2.

The `GAMEPAD` commands. Controllers are read with `DEVICE GAMEPAD` here, see [What MMB4M adds](commands.md). `WII NUNCHUCK OPEN` and `DEVICE(NUNCHUCK ...)` read one as a Nunchuk.

Everything a Mac does differently in general, from pins and flash memory to `CSUB` and timing, is on [Differences](differences.md).
