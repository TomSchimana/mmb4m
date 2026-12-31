# Text and fonts in a window

Write into a window in several sizes, centred, turned or in a font of your own.

```basic
GRAPHICS WINDOW 0, 640, 320
GRAPHICS WRITE 0
CLS RGB(20, 24, 40)
TEXT 320, 50, "Game over", "CM", 5, 1, RGB(YELLOW), -1
TEXT 320, 110, "Score 4711", "CM", 3, 1, RGB(WHITE), -1
TEXT 20, 160, "left", "LT", 4, 1, RGB(CYAN), -1
TEXT 620, 160, "right", "RT", 4, 1, RGB(CYAN), -1
TEXT 320, 260, "twice as big", "CM", 1, 2, RGB(GREEN), -1
TEXT 40, 230, "upwards", "CMU", 1, 1, RGB(WHITE), -1
```

![Game over in large yellow letters, the score below, one word at the left and one at the right edge, one at double size and one that runs upwards](images/text-and-fonts.webp)

```text
TEXT x, y, text$ [, place$] [, font] [, scale] [, colour] [, background]
```

A background of `-1` leaves what is behind the letters. A number has to become text first, with `STR$`.

## Where it stands

`place$` has a letter for each direction, and a third turns the text:

| First | Second | Third |
| --- | --- | --- |
| `L` starts at x | `T` hangs below y | `N` normal |
| `C` is centred on x | `M` is centred on y | `U` runs up, `D` runs down |
| `R` ends at x | `B` stands on y | `V` letters under each other, `I` upside down |

## The fonts

| Font | Pixels | Good for |
| --- | --- | --- |
| 1 | 8 x 12 | normal text |
| 2 | 12 x 20 | menus |
| 3 | 16 x 24 | headings |
| 4 | 10 x 16 | text that is easy to read |
| 5 | 24 x 32 | titles |
| 6 | 32 x 50 | large numbers, it has only digits and a few signs |
| 7 | 6 x 8 | small notes |
| 8 | 4 x 6 | very small notes |
| 9 | 8 x 10 | normal text, a little lower than font 1 |

`FONT 4, 2` sets font and scale for every `TEXT` that names none. `MM.INFO(FONTWIDTH)` and `MM.INFO(FONTHEIGHT)` give the size of a letter, so you can work out how much fits.

## A font of your own

`DefineFont` in a program and `LOAD FONT "tiny.fnt"` from a file both bring one in. A loaded one takes the place of **font 8** until the program ends. Fonts made for the PicoMite and the Colour Maximite 2 fit, because the format is the same. A file must begin with `DefineFont #8`.

## Umlauts

The built-in fonts have no umlauts, so `TEXT` shows wrong signs for `ä`. The terminal shows them with `PRINT`.

Fonts 1 and 4 have more signs from 128 to 255, arrows, box lines and Greek letters among them. `CHR$(164)` is the euro sign.
