[← Documentation](README.md)

# Colour Maximite 2 programs

Start the interpreter as a Colour Maximite 2 and most of what a CMM2 program expects comes back.

```sh
mmbasic -s "Colour Maximite 2" prog.bas
```

`CMM2` works as a short form, and [Running MMB4M](running.md) lists every device. Give the device on the command line rather than with `OPTION SIMULATE` inside the program, so the program runs as that device from its first line.

## What comes back

`MODE`, the `PAGE` commands, `FRAMEBUFFER`, `MAP`, `TILE`, `CONTROLLER CLASSIC`, `NUNCHUK` and `MOUSE`, and `WII`. `OPTION DEFAULT MODE n [, 16]` at the prompt sets the mode every program starts in as a Colour Maximite 2, and is kept.

`MODE n, 4` and `MODE n, 1` give the screen of a PicoMite in the sizes of the Colour Maximite 2, as version 8 does. `OPTION PICOMITE VGA`, `HDMI` or a PicoMite's name goes over to that device, and `OPTION PICOMITE NONE` comes back. After `HDMI` a resolution can follow, as in `OPTION PICOMITE HDMI, 1280x720`.

The commands only a Colour Maximite 2 has, such as `CC`, `CAN` or `DAC`, are commands in this mode only; elsewhere their names are free for variables, see [Compatibility](compatibility.md).

`MM.DEVICE$` and `MM.INFO$(DEVICE)` report the simulated device, which is what most programs check, and `MM.INFO$(PLATFORM)` answers `CMM2`. `MM.INFO$(DEVICE X)` still reports the real one.

Enter gives a program reading `INKEY$` a `CHR$(13)` and a `CHR$(10)`. `OPTION CRLF` changes it.

USB controllers appear as Wii Classic controllers or Nunchuks on I2C, in the order a CMM2 program expects: USB1 as I2C3, USB2 as I2C1, USB3 as I2C2. `CLASSIC()` and `NUNCHUK()` read them. For a Nunchuk the left stick or the d-pad is its stick, A its Z button and B its C button; it is tilted with a controller that has motion sensors. `NUNCHUK(T)` answers with the number of a Classic controller, because every controller here has all of its buttons.

The first `GUI` command shows the Colour Maximite 2's drawn pointer in the window, and `CLS` leaves the GUI controls on the screen.

The window is scaled up as far as your display allows. `OPTION AUTOSCALE OFF` stops that.

A few things of the Colour Maximite 2 work in every mode, without `-s`. `CFUNCTION` blocks load, `>>>` shifts right keeping the sign, `MM.POS` gives the cursor's column, a `SUB MM.PROMPT` prints the prompt, and `AUTOSAVE N` takes a program without echoing it. `DRAW3D`, `TURTLE`, `MATH` and the sounds of `PLAY` work there too.

## What does not

Box-drawing characters need `OPTION CODEPAGE CMM2`, see [Options](options.md).

Everything a Mac does differently in general, from `PRINT` to `CSUB` and timing, is on [Differences](differences.md).
