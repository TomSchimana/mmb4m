# Compatibility

Find out whether a program from a PicoMite or a Colour Maximite 2 runs here, and how to start it.

Four rules decide it.

## What both machines have works everywhere

The language the two share, and what [MMB4M adds](added-by-mmb4m.md), needs nothing special:

```sh
mmbasic prog.bas
```

## What belongs to one machine

Some commands exist on one machine only, such as `PAGE` on the Colour Maximite 2 or `RESOLUTION` on a PicoMite. They are there when you start as that machine:

```sh
mmbasic -s CMM2 prog.bas
mmbasic -s PicoMiteVGA prog.bas
```

| Look for these words | Start with |
| --- | --- |
| `PAGE`, `MODE 1, 8`, `CLASSIC`, `NUNCHUK` | `-s CMM2` |
| `MODE 2`, `FRAMEBUFFER`, `TILE` | `-s PicoMiteVGA` |
| `RESOLUTION` | `-s PicoMiteHDMI` |
| a screen of 320 by 320 | `-s PicoCalc` |
| `MODE` in a program for Windows | `-s MMB4W` |
| `GRAPHICS WINDOW`, `CONSOLE`, `SYSTEM` | nothing |

A name such as `lcd` or `cc` is free without `-s`, so it can be a variable or a `SUB` of yours.

[Colour Maximite 2 programs](cmm2.md) and [PicoMite programs](picomite.md) say what each brings.

## Hardware is known, but not there

`I2C`, `SPI`, `PWM`, `SETPIN` and the like stop with `Not supported on this platform`. A program can catch that and go on without its sensor:

```basic
ON ERROR SKIP
I2C OPEN 100, 1000
IF MM.ERRNO THEN PRINT "No I2C here, the sensor is left out."
```

```text
No I2C here, the sensor is left out.
```

## Some names are taken

Newer commands take their names. A `SUB` called `map`, `frame`, `tile`, `type` or `var` in an old program needs another name, and so do most arrays. A plain variable may keep it.

## One program for both sides

`MM.DEVICE$` says where a program runs. It is `MMB4M` on a Mac, `MMB4L` on Linux, and the machine's name with `-s`:

```basic
IF MM.DEVICE$ = "MMB4M" OR MM.DEVICE$ = "MMB4L" THEN
  GRAPHICS WINDOW 0, 640, 480
  GRAPHICS WRITE 0
ENDIF
CIRCLE MM.HRES / 2, MM.VRES / 2, 50
```

What stays different is on [Differences](differences.md).
