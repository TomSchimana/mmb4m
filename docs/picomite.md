# PicoMite programs

Run programs for a PicoMite, a PicoCalc or a Game*Mite on your computer, with their screens.

```sh
mmbasic -s PicoMiteVGA game.bas
```

Much of a PicoMite's language works without `-s`. You need it for the screen.

```basic
MODE 2
FOR i = 0 TO 15
  BOX (i MOD 4) * 80, (i \ 4) * 50 + 20, 74, 44, 1, RGB(WHITE), RGB(255 * (i AND 1), 85 * ((i \ 2) AND 3), 255 * (i \ 8))
NEXT
TEXT 160, 228, "MODE 2", "CM", 1, 1, RGB(WHITE)
```

![Sixteen boxes in the sixteen colours of a PicoMite](images/picomite.webp)

| Device | What it is |
| --- | --- |
| `PicoMiteVGA` | `MODE 1` is 640 by 480, `MODE 2` is 320 by 240 |
| `PicoMiteVGAUSB` | the same with a USB keyboard |
| `PicoMiteHDMI` | also `RESOLUTION`, up to 1280 by 720 |
| `PicoCalc` | a screen of 320 by 320 |
| `GameMite` | a screen of 320 by 240, its buttons on a controller |

## What comes back

- **Screen.** `MODE`, `FRAMEBUFFER`, `MAP`, `TILE` and the drawing commands. `PRINT` writes on the screen and in the terminal.
- **Keys.** `KEYDOWN` for keys that are held. Enter gives `CHR$(13)`.
- **Nunchuk.** `WII NUNCHUCK OPEN` reads a controller as one.
- **Name.** `MM.DEVICE$` is the machine's.

`OPTION DEFAULT MODE 2` at the prompt sets the mode every program begins with. Each machine keeps its own.

`PicoCalc` calls itself `PicoMite`, as the real one does, and has its name in `MM.INFO$(PLATFORM)`.

## What to change

| In the program | Do this |
| --- | --- |
| `GAMEPAD` | use [`DEVICE GAMEPAD`](controllers.md) |
| `PAGE` | the program is for a [Colour Maximite 2](cmm2.md) |
| `SETPIN`, `I2C`, `SPI`, `PIO` | stop with an error, see [Compatibility](compatibility.md#hardware-is-known-but-not-there) |
| `CSUB` | cannot run, it is code for the machine's processor |

In `MODE 1` a pixel can have any colour here, where the machine has two per tile.

[Moving programs](moving-programs.md) brings yours over by WiFi, cable or SD card.
