[← Documentation](README.md)

# Compatibility

MMB4M tries to run every MMBasic program written for a PicoMite or a Colour Maximite 2. Four rules decide what a program finds here.

## What both devices share works everywhere

Without `-s`, MMB4M understands the language the PicoMite and the Colour Maximite 2 have in common, and what it adds itself, see [What MMB4M adds](commands.md). A program that keeps to that runs as it is.

## What belongs to one device comes with -s

Some things exist on one device only and make no sense elsewhere, or get in the way there. Screen modes are the oldest example: `MODE` is there when MMB4M is started as a device that has modes, and not otherwise.

Commands work the same way. `CC` exists only on the Colour Maximite 2, `LCD` and `PIO` only on the PicoMite. As commands they would stop any other program that uses `cc` or `lcd` as a variable name. So they are commands only when MMB4M runs as their device, and ordinary names everywhere else.

```sh
mmbasic -s CMM2 prog.bas
mmbasic -s PicoMiteVGA prog.bas
```

What each device brings back is on [Colour Maximite 2 programs](cmm2.md) and [PicoMite programs](picomite.md).

## Hardware is recognised, not run

A Mac has no pins, no buses and no radio. The commands, functions and options for them, such as `I2C`, `SPI`, `PWM`, `WEB`, `SETPIN pin, AIN`, `OPTION LCDPANEL` or `MM.INFO(PIN ...)`, stop with `Not supported on this platform`. So do the loadable programs of version 8 (`RUN "name.app"`, `USER`) and `CSUB` and `CFUNCTION` code. A name that only one board has, such as `BACKLIGHT` or `DAC`, is still free for a subroutine or variable of your own when you start without that board's `-s`.

A program can catch that error and carry on without the hardware:

```basic
ON ERROR SKIP
I2C OPEN 100, 1000
IF MM.ERRNO THEN PRINT "No I2C here, the sensor is left out."
```

## What is not built yet says so

The commands, functions and options of version 8 that MMB4M does not have yet, such as `PLAY SAMPLE`, `MOUSE` or `GUI SLIDER`, stop with `Unimplemented:` and the name. A program can catch that error too.

The commands of version 8 take their names. A variable or subroutine called `map`, `frame`, `tile`, `type` or `var` must be renamed. The [roadmap](../ROADMAP.md) says which version brings each.
