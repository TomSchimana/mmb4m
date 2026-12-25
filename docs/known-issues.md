[← Documentation](README.md)

# Known problems

Defects in the current version, and what has not been tested. What a Mac does differently on purpose is on [Differences](differences.md).

## Defects

- Text of several lines pasted into the editor (`EDIT`) loses characters: after Enter the editor draws the whole screen and drops what arrives meanwhile. A single line pastes whole, and typing by hand is not affected. Paste a whole program with `AUTOSAVE "name.bas"` instead, which takes it without loss; F1 ends it. Found in MMB4M 0.1.4; the defect is in MMB4L up to v0.8-alpha.2, commit b304db9, and every MMB4M version has it

- `TAB()` counts a wide character, such as a Chinese, Japanese or Korean character or an emoji, as one column, while a terminal shows it in two, so what follows lands one column further right for each. Letters such as umlauts (ä, ö, ü) count right. Found in MMB4M 0.2.1

- `DIM s AS STRING LENGTH 20` gives `s` the full 255 characters: a `LENGTH` after the type has no effect, as on the PicoMite, the Colour Maximite 2 and MMBasic for Windows, whose programs write it that way. Write `DIM s LENGTH 20 AS STRING` for the limit to apply

## Tested and untested

The Apple Silicon and the Intel build both start and run programs. A graphics program using `GRAPHICS WINDOW`, `GRAPHICS BUFFER` and `GRAPHICS COPY` runs. A large CMM2 program using `MODE` and `PAGE WRITE` runs when started with `-s`. Thirteen checks run before a release. They cover the source being unchanged from its origin, the patches, the version numbers, the licence conditions, the wording, privacy, the binaries being what they claim, the interpreter running the test programs, MMBasic for Linux's own test suite, its behaviour in a real terminal, the sound it produces, and every fix failing on the version before.

Untested: serial ports, and VS Code as editor. `GIT PUSH` has been tried with a stand-in for GitHub, not with GitHub itself. The mouse, the GUI controls, the keyboard on the screen and game controllers have been driven by a script, not with a real mouse, touch screen or controller. The new sounds have been measured, and nobody has listened to them. The windows of `TURTLE`, `DRAW3D`, `RAY`, `MAP` and `TILE`, `FM` in a window or with a picture or sound file, and `ZMODEM` with a terminal program on a Mac have not been looked at. The internal editor has been driven by a script, not used by hand.
