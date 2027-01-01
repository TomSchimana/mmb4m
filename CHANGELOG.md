# Changelog

## 0.9.7

Not released yet.

### Fixed

- A variable or an array can have a command's name when you write its type letter: `box%(1) = 5`, `DATA% = 5`, `RUN$ = "x"`. The array was taken for the command, `DATA% = 5` left the variable at 0 without a word, and `FLAGS% = 5` set the flags. Without the letter they are the commands, as before.
- `LIST ALL #1, "other.bas"` to `LPT1:` prints under the name of that file. It had the name of the running program.
- `DRAW3D CREATE` needs no colours for the lines and the faces.
- `PLAY TONE` with two different frequencies ends without a click. The right side was cut off in the middle of its wave.
- In the editor, `F3` and then `Esc`, or a text that isn't there, no longer ends the editor at the next key. In a longer program the cursor was lost.
- `OPEN "/dev/stdin" FOR INPUT` gets everything that comes through a pipe. The beginning was missing, and of a short input nothing was left. On a Mac that went for `< file` too. `OPEN "/dev/stderr" FOR APPEND` works in a pipe too, it was `Illegal seek`.

**With `-s` and a PicoMite**

- `RGB(GRAY)`, `RGB(LIGHTGRAY)` and, with `PicoMiteHDMI`, `RGB(BROWN)` are the PicoMite's colours. They were the darker ones of the Colour Maximite 2.
- `LINE x, y` without its end goes to the print position, and `PIXEL x, y, -1` moves that position. Both were errors.
- `OPTION LEGACY ON` has the colours 0 to 15. It stopped at 7.

## 0.9.6

This release corrects faults, most of them older than MMB4M. The largest group is about your own functions: one in an argument no longer disturbs the statement it is in.

The [documentation](docs/README.md) is written anew: a page for each topic, from the first program to the web server, with pictures, recordings and 14 whole programs to try. MMBasic itself has nothing new.

### Changes that can affect your programs

- `ERASE`, `REDIM`, `SAVE CONTEXT CLEAR` and `LOAD CONTEXT` in a `FUNCTION` are refused for a variable in the line that calls the function: `Invalid in a function`. That line is still using it. Every other variable can go, as before. The PicoMite and the Colour Maximite 2 refuse all of them there.
- `CLEAR` in a `SUB` or `FUNCTION` is refused, as on the PicoMite and the Colour Maximite 2.
- `EXIT FOR`, `EXIT DO` and `CONTINUE` in a `SUB` or `FUNCTION` are for its own loops. They ended the loop the `SUB` was called from, and the `SUB` never came back. Without a loop of its own you get `No FOR loop is in effect` now. A `GOSUB` can still leave the loop around it.
- `EPOCH` and `DAY$` refuse a day the month doesn't have, such as 31-02-2025, and text that is no number. `EPOCH` gave the 3rd of March.
- Shifts by 64 and more give 0. `1 << 64` was 1. `>>>`, which keeps the sign, gives -1 for a negative number.
- A web request your program does not answer in time gives a warning. It ended the program, and with it the server, for one request.
- The Intel version needs macOS 11 or later. It said 10.13, which Apple's tools no longer support and nobody had tried.
- `PLAY VOLUME` counts for `PLAY TONE` too, as on the PicoMite and the Colour Maximite 2. `PLAY SOUND` keeps to the volume of its own, as there.
- `LINE` with a width draws it for a slanted line as well, as on the PicoMite and the Colour Maximite 2. Such a line was 1 pixel wide whatever you asked for.
- In a pipe and in a file of the shell, lines end in LF alone, as those of other tools do. They ended in CR LF. A CR your program prints itself stays.
- `DIM name AS STRING LENGTH 20` takes the length, in `LOCAL` and `STATIC` too. It was passed over without a word, and the string held 255 characters. A longer text is `String too long` now.
- `CIRCLE` with arrays draws each radius as you give it. It was one less.

### Fixed

**A function in an argument**

- Your `FUNCTION` in an argument can use the same command or function as the line it is called from. The results were mixed up in many places, among them `INSTR`, `MID$`, `LONGSTRING`, `MATH`, `SPRITE`, `DRAW3D`, `FRAME` and `POLYGON`, and a few ended MMBasic.
- Each argument is worked out once. `READ a(f())`, `MID$(s$(f()), 1, 1) = "x"`, `INC a(f())` and others called the function twice.
- A string keeps the text it had when the statement came to it. `s$ + Change$()` joined the changed `s$`.
- `SELECT CASE F$` in the `FUNCTION F$` itself leaves its result alone. The function gave back characters of something else.
- `SQL EXEC` with several statements works out the values of each when it is its turn.

**A `SUB` with one letter**

- After a `SUB` with a name of one letter and no arguments the rest of the line runs. `s:PRINT 1` left out the `PRINT`, `FOR i = 1 TO 3:s:NEXT` ran once, and `IF ok THEN s:PRINT 1` was an error.

**Numbers and strings**

- A `FOR` up to 9223372036854775807 or down to the smallest integer ends.
- `\` and `MOD` of the smallest integer by -1 no longer stop MMBasic on an Intel or AMD processor.
- `MATH POWER` of integers is exact as long as the result fits an integer, and `MATH C_AND`, `C_OR` and `C_XOR` round floats as `AND`, `OR` and `XOR` do.
- `STRING$`, `PRINT @` and `MEMORY SET` refuse numbers that are too large. They cut them.
- A number with an exponent never has 10 before its point. `PRINT 9.99999999999E20` gave `10e+20`, it is `1e+21`.
- `DIM a("x")` is the error `Dimensions`. It made an array of any size.
- `LONGSTRING BASE64 ENCODE a%(), a%()` encodes a long string into itself.
- `PRINT @(x, y) Name$()` prints at that place when the function `Name$` prints something itself. The text came behind that.
- `FORMAT$` prints `%%` as a percent sign, as in `FORMAT$(5, "%g%%")`.
- `MATH(BASE64 DECODE)` steps over line ends.
- `MID$(a$, 2, 3) = a$` puts the whole of `a$` in. The end was wrong.
- `TAB()` counts Chinese, Japanese and Korean characters and emoji as two columns.
- A long string with an impossible length in its first element gives `Invalid long string`. MMBasic crashed.
- With an element for an array parameter, as in `show a(3)`, the array in the `SUB` ends where `a()` ends, and `BOUND` says so. It could be read and written past the end. With `BYVAL a()` in the `SUB` it is the error `Dimensions`; MMBasic crashed.

**In the shell**

- `EOF(#0)` tells your program when there is nothing more in the pipe, as in `ls | mmbasic list.bas`. It was 1 from the start, and `LINE INPUT` went on with empty lines.
- MMBasic's editor saves a program that begins with `#!` with LF. With CR LF the shell could not start it.

**Graphics and controls**

- `LINE` takes a width below 0, which lies on both sides of the line.
- `CIRCLE` with a border wider than its radius, `LINE` with two numbers only and `POLYGON` with its numbers of corners in an array of floats no longer end MMBasic or read what is not theirs. Nor does `CIRCLE` with an aspect below 0 or with one or a radius that is very large, or `BLIT FRAMEBUFFER` with a width below 1.
- A thick ring is the disc less the inner disc. It was one pixel too wide on the right, and one with a radius of some thousand was `Out of memory`.
- `BOX` one pixel wide or high has its border, and sides that meet are no longer painted over by the fill. `RBOX` one pixel wide or high stays inside itself.
- A filled `CIRCLE` with a border thicker than half its width has no centre left. The centre was drawn wider than the circle.
- `SPRITE(N)` before a window is open gives 0. It ended MMBasic.
- `SPRITE LOADARRAY` for a sprite that is there already is still an error, and the sprite keeps its picture. The next `SPRITE HIDE SAFE` or `SPRITE SCROLL` ended MMBasic.
- The alignment of `TEXT` and `GUI CAPTION` in a variable is what the variable holds. A `c$` that held `"M"` also centred the text, for the C in its name.
- `GUI HIDE` and `GUI DISABLE` close the keypad or list of their control. It stayed, and no other control could be pressed.
- A control that changes under an open keypad or list no longer draws over it, such as a `LED` that goes out. `MSGBOX` closes the keypad first.
- `ERASE` of an array that `PLAY ARRAY` or `PLAY SAMPLE` is playing ends the sound, so do `REDIM` and `CLEAR`. A `LISTBOX` whose array you `ERASE` or `REDIM` shows the new one of that name.

**The rest**

- `CONTINUE` after `CLEAR` is `Cannot continue`. The program went on with all its variables 0.
- `LOAD CONTEXT` refuses a structure whose `TYPE` has other members in the program that loads it. Its numbers were nonsense.
- `LOG` takes several values with a comma between them, as in `LOG "x", x`.
- `MM.INFO(EXISTS file$)` and `dir$` are variables there. The names were taken for the keywords `FILE` and `DIR`.
- A web server takes a new visitor when eight earlier ones were never answered. It kept everybody out for more than 20 seconds. Peter Mather fixed this on the PicoMite.
- A web page with a slow `FUNCTION` in an `{expression}` no longer ends your program when a second visitor comes.
- `SELECT CASE` with hundreds of texts that are worked out ends. It stopped with `Out of temporary memory buffers`.
- After an error in a `READ` that `ON ERROR SKIP` skips, `MM.INFO(LINE)` is the line of the `READ`, not that of its `DATA`.
- `CALL("f$", (3), "ab")` passes every argument. One in brackets at the start made the others disappear.
- A call with 25 long arguments on a nearly full line works. It ended MMBasic.
- An error in a `SUB` or `FUNCTION` that is written in one line names that line, not the line of the call. After an interrupt through a label, `MM.INFO(LINE)` and errors are back in the program's line.
- An error behind `ELSE`, `ENDIF`, `LOOP`, `NEXT` or `END SELECT` on the same line names that line, not an earlier one. An error in an `#INCLUDE` file with a comma in its name has a line too.
- `LIST CSUBS` in a program keeps its variables.
- `SYSTEM GETENV` into a string that is too short is an error.
- Two MMBasic started at the same moment for the first time both start.

Built from MMBasic for Linux 0.8 alpha 2, commit `b304db9`.

## 0.9.5

A web server keeps running when two visitors come at once. The rest are smaller fixes.

### Fixed

- `WEB TRANSMIT FILE` sends a long file to its end when a second visitor asks for something meanwhile. The program ended with `No response to request`. The second visitor's request waits now, and your program gets its full time to answer it.
- `OPTION EXPLICIT` stays on after an error in an `{expression}` of a page. With `ON ERROR SKIP` it was off for the rest of the program.
- An interrupt of `PLAY TTS` can wait until `MM.INFO$(SOUND)` is `OFF`. With three texts or more it waited forever.
- `MATH SENSORFUSION MAHONY` goes on after a value that is no number. The angles stayed at 0.
- `STR$(-9223372036854775808.0, 1, 2)` gives all its digits again. With zeros in front, the minus sign of this number is before them. `PRINT 5E-324` prints the number in place of `INFe-323`.

Built from MMBasic for Linux 0.8 alpha 2, commit `b304db9`.

## 0.9.4

Your programs can print. Open `LPT1:` like a file, write to it, and `CLOSE` sends it to your printer.

```basic
OPEN "LPT1:" FOR OUTPUT AS #1
PRINT #1, "Hello"
CLOSE #1
```

### New

**Printing.** `OPEN "LPT1:"` prints on the printer your computer uses, as version 8 does on a network printer. Options for the system's `lp` go behind the colon, such as `"LPT1:-n 2"` for two copies. [Printing](https://github.com/TomSchimana/mmb4m/blob/main/docs/differences.md#printing) says more.

**Lists in a file.** `LIST VARIABLES`, `LIST COMMANDS`, `LIST FUNCTIONS`, `LIST COLLISIONS`, `LIST TYPE` and `MEMORY` take a file number, as in `LIST VARIABLES #1`. With `LPT1:` you get them on paper.

### Changes that can affect your programs

- `LOAD FONT` reads everything up to `End DefineFont`. A file with other text behind the font and without that line is refused now.

### Fixed

- `FORMAT$` gives the right text when a string function is in its number, as in `FORMAT$(LEN(STR$(x)), "%g")`. It gave the string of that function.
- `LOAD FONT` takes files with comments, blank lines and an indent, such as the font in the Colour Maximite 2's manual.
- `TAB` and the comma in `PRINT` are at the right column after an escape sequence, for example one that sets a colour. Thomas Hugo Williams fixed this in MMBasic for Linux.

This one was ours.

- `LIST TYPE name` can have another command behind it on the same line.

Built from MMBasic for Linux 0.8 alpha 2, commit `b304db9`.

## 0.9.3

Your programs are online. `WEB` fetches pages, runs a web server and copies files to a Colour Maximite 2 or a PicoMite, over the network your computer already has. And `PLAY TTS` speaks six languages.

```basic
OPTION TCP SERVER PORT 8080
PLAY TTS VOICE "de"
PLAY TTS "Guten Tag, ich spreche Deutsch."
```

### New

**The network.** `WEB` works as in version 8: a client with and without encryption, a web server that puts your variables into its pages, MQTT, UDP, TFTP, ping and the time from a time server. [The network](https://github.com/TomSchimana/mmb4m/blob/main/docs/network.md) has programs to start with.

**Voices.** `PLAY TTS` speaks UK and US English, German, French, Spanish and Italian, as on the Colour Maximite 2. `PLAY TTS FILE` reads a text file out. The voices are a download of their own, [mmb4m-voices.zip](https://github.com/TomSchimana/mmb4m/releases/latest/download/mmb4m-voices.zip), and you copy them to their place once. [Speech](docs/speech.md) shows how. Without them SAM speaks, as before.

**GPS.** A receiver on a serial port is opened with `OPEN ... AS GPS` and read with `GPS()`. `STAR` tells you where a planet or a star is, seen from there.

**Restarting.** `WATCHDOG` starts MMBasic afresh when a program hangs, and `CPU RESTART` does it when you say so. With `OPTION AUTORUN ON` your program runs again by itself. `CPU SLEEP` and `RTC` work too.

**At the prompt.** `x + 3` and `SIN(x) * 2` print their result, as on the PicoMite. Until now only an expression that starts with a number or a bracket did.

**File manager.** `FM` shows GIF images.

**Mistakes on the command line.** A wrong device, option or log level, or one that is missing, gets an answer that shows the whole choice. For a device or an option it names the nearest one too.

**Status.** `mmbasic --status` shows the machine, the editor and whether it can be found, MMBasic's folder and the options you have changed.

**More help.** `mmbasic --help editor` says how to use your own editor with `EDIT`, and `mmbasic --help tips` what is good to know on your system, such as `OPTION COMPILE ON` for faster programs.

### Changes that can affect your programs

- `TURTLE ARCLEFT` and `ARCRIGHT` go forwards, each to the side it names, and so does `ARC` with a negative angle. A drawing made with them looks different now.
- `RBOX` with arrays rounds the corners with a radius of 10 when you give none, as a single box does. It was 1.
- `VOICE`, `FILE` and `CLOSE` behind `PLAY TTS` are commands now. If a string of yours has one of these names, write it with its `$` there.
- `EVAL` stops with `String too long` when its text has more than 253 characters.

### Fixed

These come from the Colour Maximite 2, version 8.00.00RC7.

- Under `OPTION BASE 1`, `SORT` with a start position sorts to the end, and `LONGSTRING SETBYTE` and `LGETBYTE` reach the last bytes.
- `MATH SCALE`, `ADD`, `POWER`, `SHIFT` and `INTERPOLATE` call a function you give them as the number once, no longer twice.
- `STR$` and `MATH V_PRINT` show numbers from 9.2E18 on right. `STR$(1E20, 1, 2)` is `1.00e+20`.
- `MATH SENSORFUSION` gives the right angles while something turns, and you can leave out the magnetometer's values.
- `EVAL` goes on after a `CHR$(0)` in its text.
- `CTRLVAL` of a caption with several lines erases all of the old ones.
- MIDI controller 121 ends the notes the pedal was holding.

This one was ours.

- `FRAME()`, `RAY()`, `TOUCH()` and `MOUSE()` give the right value when their argument is worked out with a fraction or a variable that isn't an integer, as in `RAY(CELL x + 0.5, y)`. They gave the argument back, or stopped with an internal fault.

Built from MMBasic for Linux 0.8 alpha 2, commit `b304db9`.

## 0.9.2

Your programs can talk. `PLAY TTS` speaks English with the voice of the Colour Maximite 2. MMB4M is there to download for Linux too, for Intel and AMD processors and for 64-bit ARM.

```basic
PLAY TTS "Hello, I am your Mac."
DO WHILE MM.INFO(SOUND) = "TTS" : PAUSE 10 : LOOP
PLAY TTS "And I can sound like this.", 92, 60, 190, 190
```

### New

**Speech.** `PLAY TTS` speaks a text while your program goes on. Speed, pitch, mouth and throat change the voice, and a subroutine can be called at the end. `PLAY TTS PHONETIC` takes phonemes, for words it says wrong. The voice is SAM, the Software Automatic Mouth from 1982.

**Resolutions.** With `-s PicoMiteHDMI`, `RESOLUTION` knows all of the PicoMite's sizes, from 640x480 to 1280x720, each with its modes. `OPTION PICOMITE HDMI, 1024x768` takes them too.

**Linux.** There are downloads for Intel and AMD processors (x86_64) and for 64-bit ARM (aarch64), such as a Raspberry Pi. The original for Linux is [MMB4L](https://github.com/thwill1000/mmb4l) by Thomas Hugo Williams, the official one, and MMB4M builds on it. The [README](https://github.com/TomSchimana/mmb4m#on-linux) says which file is yours.

**Help.** `mmbasic --help` shows at a glance how to start it, and `mmbasic --help devices`, `prompt`, `run` and `files` tell you more.

### Changes that can affect your programs

- `MATH SCALE` from an integer array into an integer array rounds, as in version 8. A scale of 0.5 makes 3 into 2, where it gave 1.

Built from MMBasic for Linux 0.8 alpha 2, commit `b304db9`.

## 0.9.1

Paste a whole program into the editor and it arrives as you copied it. `A:/`, `B:/` and `C:/` are folders of their own, so a game can keep its scores where it did on the Colour Maximite 2.

```basic
OPTION ERROR CONTINUE
OPEN "A:/scores.txt" FOR INPUT AS #1
IF MM.ERRNO THEN PRINT "No scores yet"
```

### New

**Drives.** `A:/`, `B:/` and `C:/` are three folders in MMBasic's directory, `~/.config/mmbasic/`. Before, `A:/scores.txt` meant the top folder of your Mac, where a program may not write.

**Editor.** Text you paste into `EDIT` goes in at once, with its indents and line breaks as they were.

**File errors.** After `OPTION ERROR CONTINUE` a missing file no longer stops the program. It goes on with the next statement, and `MM.ERRNO` and `MM.ERRMSG$` say what happened. `OPTION ERROR ABORT` switches back.

**Which machine.** `MM.DEVICE$` and `MM.INFO$(DEVICE)` answer `MMB4M` on a Mac, so a program can tell it from Linux.

**On Linux.** With `-s`, a program finds `Data/Level1.map` when it asks for `data/level1.MAP`, as on the machines and on a Mac. `EDIT` opens MMBasic's own editor, `OPTION EDITOR NANO` brings nano back.

`MM.INFO(HARDWARE)` works with `-s CMM2`.

### Changes that can affect your programs

- A program that asks for `MMB4L` and doesn't know `MMB4M` still gets `MMB4L` on a Mac.
- `A:`, `B:` and `C:` in a file name no longer mean the top folder of the disk.

### Fixed

- `mmbasic "my game.bas"` runs a program with a space in its name.
- Cmd-Q closes the window and ends the program.
- `RUN "game"` runs `game.bas` when there is a folder `game` beside it.
- MMB4M builds on a Linux with a glibc older than 2.36.

Built from MMBasic for Linux 0.8 alpha 2, commit `b304db9`.

## 0.9.0

Your programs can use the mouse, put buttons and sliders in the window and play MIDI files. A compiler makes loops and calculations about twice as fast.

A window with two buttons, one of them plays a note:

```basic
GRAPHICS WINDOW 0, 640, 480
GRAPHICS WRITE 0
PLAY MIDI
GUI INTERRUPT pressed
GUI BUTTON #1, "Play", 20, 20, 120, 40
GUI BUTTON #2, "End", 160, 20, 120, 40
DO : PAUSE 10 : LOOP UNTIL done
END

SUB pressed
  IF CLICK(REF) = 1 THEN PLAY NOTE ON 0, 60, 100
  IF CLICK(REF) = 2 THEN done = 1
END SUB
```

### New

**Mouse and controls.** `MOUSE()`, `CLICK()` and `TOUCH()` read the mouse and a touch screen. `GUI BUTTON`, `SWITCH`, `SLIDER`, `LISTBOX`, `TEXTBOX`, `GAUGE` and the other GUI controls work in the window, `CTRLVAL()` reads and sets them, and `MSGBOX()` asks a question. `KEYBOARD ON` shows a keyboard at the bottom of the window.

**Sound.** `PLAY MIDIFILE` plays a MIDI file, `PLAY NOTE` a single note and `PLAY OPL` the music of old PC games. `PLAY ARRAY` and `PLAY SAMPLE` play sound from an array. `PLAY MODSAMPLE` can loop a sample and change its pitch while it plays, for an engine that follows its revs. `PLAY BBC SOUND` and `PLAY BBC ENVELOPE` work as on the BBC Micro.

**Game controllers.** `NUNCHUK()`, `WII` and `DEVICE(NUNCHUCK ...)` read a controller as a Wii Nunchuk. `DEVICE(GAMEPAD ...)` also gives its d-pad and motion sensors.

**Faster programs.** Type `OPTION COMPILE ON` once, and from the next `RUN` your programs are compiled while they run.

**GitHub.** `GIT CLONE`, `PULL`, `PUSH`, `STATUS` and `LOG` keep a folder in step with a repository.

**At the prompt.** Type `3 * 4` and you get the result. `+ 5` goes on from there.

**Graphics.** `LINE AA` draws a smooth line, and `FRAMEBUFFER WAIT` waits for the next frame. `LOAD PNG` also reads files with a palette or in grey. With `-s CMM2`, `OPTION PICOMITE` runs a PicoMite's program.

**Neural networks.** `NN` runs a small one on an array, a picture or a part of the screen.

Also new are `PLAY LOAD SOUND`, `SETTICK FAST`, `GETSCANLINE`, `REFRESH`, `BLIT MEMORY332`, `AUTOSAVE APPEND`, `OPTION LEGACY`, `OPTION EDIT FONT` and `OPTION ESCAPE OFF`. A program can have 2048 subroutines, functions and labels.

### Changes that can affect your programs

- `CLASSIC(LX)` and the other axes and triggers give 0 to 255. They gave -32768 to 32767.
- `CONTROLLER NUNCHUK OPEN` opens a Nunchuk. It opened a Classic controller.
- The end of a program closes its files, at the prompt too.
- With `-s`, `FRAMEBUFFER COPY ..., B`, `FRAMEBUFFER MERGE ..., B` and `MAP SET` wait for the next frame. A game that ran too fast now runs at the right speed.
- With `-s`, a sprite reports a collision once, when it begins. `SPRITE(C, n)` is -1 when there is none.
- With `-s`, a `DEFINEFONT` that begins below character 32 is an error.
- `ARC` and `LINE PLOT` draw as on the PicoMite.
- `SAVE IMAGE` writes a picture of up to 256 colours with a palette.
- `YMODEM` is gone.

### Fixed

- `PLAY STOP` ends a sound without a click.
- `PRINT` after `TEXT` goes on where the text ended.
- `PRINT @(x)` and `PRINT @(x, y, mode)` work.
- `DATA` takes up to 75 items, and every line can have 255 characters.
- `DIM typename a` works without `AS`.
- `DIM s$ LENGTH 5 = "a longer text"` gives the error `String too long`.
- `EXECUTE` inside a subroutine that `EXECUTE` called goes on in the right place.
- `CIRCLE` with an aspect over 1 has no gaps, so `FILL` stays inside.
- Setting the Mac's clock no longer moves `PAUSE`, `SETTICK` and `TIMER`.
- The lines you typed at the prompt are still there after `mmbasic prog.bas`.
- Several rare crashes are gone.

Built from MMBasic for Linux 0.8 alpha 2, commit `b304db9`.

## 0.7.0

This version brings turtle graphics, 3D, tile maps and text panels, and a file manager to go with them.

```basic
GRAPHICS WINDOW 0, 640, 480
GRAPHICS WRITE 0
TURTLE FORWARD 100
TURTLE RIGHT 90
TURTLE FORWARD 100
SAVE PNG "corner.png"
```

### New

**Graphics.** `TURTLE` draws with a turtle, `DRAW3D` turns and draws solid objects, `TILEMAP` draws tile maps and `RAY` a view through a maze. `MANDELBROT` draws the Mandelbrot set.

**Text panels.** `FRAME` draws panels and overlays, in the terminal and in the window.

**Effects.** `FRAMEBUFFER WARPH`, `WARPV`, `SPAN` and `AFFINE` shift, turn and zoom a picture.

**Colour Maximite 2.** With `-s CMM2`, the remaining `PAGE` commands and `FRAMEBUFFER` work. `MAP` and `TILE` set the colours on the screen.

**Files.** `FM` opens the PicoMite's file manager, with two panels to open, run, copy, move and delete files. `ZMODEM` and `XMODEM` send and receive files over the terminal.

**Editor.** It finds again, replaces, reads files in, writes them out and indents your program. The keys are at the bottom of the screen.

**Screenshots.** `SAVE PNG` saves the screen. After `OPTION PRINTSCREEN ON`, so does the Print Screen key or Ctrl-\.

**Sky.** `ASTRO`, `LOCATION` and `SLEW` tell where the sun, the moon and the planets are.

`HELP` shows the pages of a `help.txt`.

### Changes that can affect your programs

- With `-s`, black given as `RGB(0,0,0)` is transparent to `BLIT`, sprites and `PAGE COPY ,,T`.
- A NUL typed at the terminal, Ctrl-Space, no longer ends the input.
- In the editor F9 reads a file in. It drew the screen again.

### Fixed

- A line pasted into the editor keeps all its characters.
- Answering ESC with N in the editor goes on editing.
- Home and End work in tmux and screen.
- `OPEN "COMn: ..., ODD"` sets odd parity.
- `SAVE IMAGE` and `SAVE COMPRESSED IMAGE` write the right sizes into the file.
- Very deeply nested expressions give the error `Stack overflow`.
- `OPTION RESOLUTION PIXEL`, which older programs for MMBasic for Linux set, is accepted.
- Several rare crashes are gone.

Built from MMBasic for Linux 0.8 alpha 2, commit `b304db9`.

## 0.6.0

Your programs can load images straight into sprites, turn and resize them, fill areas and show animated GIFs.

```basic
GRAPHICS WINDOW 0, 640, 480
GRAPHICS WRITE 0
CLS RGB(BLUE)
LOAD GIF "fire", 20, 20
SPRITE LOADPNG 1, "ship.png"
SPRITE SHOW 1, 300, 200, 1
CIRCLE 500, 100, 50
FILL 500, 100, RGB(YELLOW)
IMAGE ROTATE 300, 200, 48, 48, 400, 200, 45
```

### New

**Images.** `LOAD GIF` shows a GIF, and an animated one keeps moving while your program runs. `IMAGE RESIZE` and `IMAGE ROTATE` draw a part of the picture larger, smaller or turned. `IMAGE WARP_H` and `IMAGE WARP_V` slant it, for a wall seen from the side.

**Sprites.** `SPRITE LOADPNG` and `SPRITE LOADBMP` make a sprite from a file. `SPRITE COPY` and `SPRITE SWAP` animate it, and `SPRITE STATIC` sets up a wall it collides with. `SPRITE SCROLLR` scrolls a part of the screen.

**Drawing.** `FILL` fills an area, and `BEZIER` draws a curve. `BOX XOR_PIXELS` combines a box with what is there. After `OPTION Y_AXIS UP`, y counts from the bottom.

**Fonts.** `LOAD FONT` loads a font file as font 8.

**Images in slots.** `FLASH LOAD IMAGE` keeps an image in a slot, and `BLIT FLASH` draws parts of it.

With `-s` and a PicoMite, `FRAMEBUFFER LAYER TOP` gives a program one more layer on top.

### Changes that can affect your programs

- With `-s PicoMiteVGA` and `-s PicoMiteHDMI`, `FRAMEBUFFER MERGE` puts buffer 2 over the frame buffer, not the layer.
- With `-s CMM2`, `BLIT READ` and `SPRITE READ` use the same buffers.
- `PIN`, `SETPIN`, `PULSE` and `PORT()` stop with `Not supported on this platform`, and so do commands for one board's hardware, such as `BACKLIGHT` or `DAC`.

### Fixed

- `SPRITE(W, n)` and `SPRITE(H, n)` give the size of a sprite that isn't shown.
- `OPEN` followed by a single word gives an error. It could crash MMBasic.

Built from MMBasic for Linux 0.8 alpha 2, commit `b304db9`.

## 0.5.0

Your programs can use structures, keep data in an SQL database and run subroutines side by side. They also run about a fifth faster.

A structure groups values under one name, and `SQL` saves it as a row in a database:

```basic
TYPE Member
  id AS INTEGER
  name AS STRING LENGTH 40
  born AS INTEGER
END TYPE
DIM m AS Member
SQL OPEN "club.db"
SQL CREATE Member
m.name = "Ann" : m.born = 1961
SQL INSERT m
SQL QUERY "SELECT * FROM member WHERE born < ?", 1970
DO WHILE SQL(FETCH m)
  PRINT m.id; " "; m.name
LOOP
SQL CLOSE
```

### New

**Structures.** `TYPE` defines one, and `DIM p(3) AS Player` makes an array of them. `STRUCT SORT p().score` sorts it.

**Databases.** `SQL` keeps tables in an SQLite file that other programs can open too.

**Threads.** `THREAD START 1, clock` runs the subroutine `clock` while your program goes on. `THREAD WAIT` waits for a thread, and `THREAD LOCK` lets several share the same data safely.

**Libraries.** With `LIBRARY LOAD "mylib.bas", RAM` as its first statement, a program uses the subroutines and functions of another file. `LIBRARY SAVE` keeps a library for all your programs.

**Several programs.** `CHAIN` starts another program and keeps the variables. `FLASH SAVE 1` puts the current program in a slot, and `FLASH RUN 1` starts it from there. `RAM` does the same until you quit. `VAR SAVE` and `VAR RESTORE` keep variables for the next time.

**Functions and arrays.** A function can return a whole array, and `READ a()` fills one from `DATA`.

**Searching text.** `INSTR` and `LINSTR` find regular expressions. This finds the 2026:

```basic
at% = INSTR("the year 2026", "[0-9]+", size%)
```

**Files.** At the prompt, `KILL "*.txt"` deletes several files and `COPY "*.bas" TO "backup"` copies several to a folder.

Also new are `ON ERROR RESTART`, `SAVE CONTEXT` and `LOAD CONTEXT`, `DATETIME$(UTC)`, daylight saving in `OPTION TIMEZONE`, and `MATH SIGMOID`, `TANH`, `SOFTMAX`, `V_OUTER`, `CONV2D` and `POOL`. A variable can have the name of a command, such as `fill = 1`.

### Changes that can affect your programs

- `EPOCH(NOW)` is the local time. Use `EPOCH(UTC)` for Unix time.
- `MM.INFO$(LINE)` is the line number alone, or `LIBRARY`.
- `FIELD$` with a space as delimiter takes several spaces for one.
- `DIM a(0)` makes an array of one element. It was an error.
- `FLASH DISK LOAD` keeps the data after you quit MMBasic. Loading the same slot again needs `, O` at the end.

### Fixed

- `SAVE IMAGE` writes the picture. The file was black.
- `SPRITE SCROLL` moves the sprites on layer 0 in the same direction as the background.
- `PAUSE` in `IF ... THEN ... ELSE` goes on after an interrupt such as `SETTICK`.
- A function can call itself more than 127 deep.
- `DATE$ =` no longer loses part of a second.
- `MM.ERRMSG$` holds the right message after a skipped error in `EXECUTE`.
- Several rare crashes are gone.

Built from MMBasic for Linux 0.8 alpha 2, commit `b304db9`.

## 0.3.1

Commands, functions and options of version 8 that MMB4M does not have yet now say so. A program stops with `Unimplemented: THREAD` instead of `Unknown command`, and can catch it.

```basic
ON ERROR SKIP
THREAD START worker
IF MM.ERRNO THEN PRINT MM.ERRMSG$
```

### Changes that can affect your programs

- `THREAD`, `TYPE`, `STRUCT`, `VAR`, `MAP`, `FRAME`, `TILE`, `FILL`, `MOUSE`, `TOUCH` and the other new words of version 8 are taken. A variable or subroutine with such a name must be renamed, as on version 8.
- `KILL` and `COPY` with `*` or `?` in the name stop with `Unimplemented`.

### Also

- `OPTION Y_AXIS`, `LEGACY`, `GUI CONTROLS` and the other version 8 options still to come say `Unimplemented` instead of `Unknown option`.
- So do `PLAY SAMPLE`, `GUI SLIDER`, `SPRITE STATIC`, `FRAMEBUFFER LAYER TOP`, `MM.INFO(THREAD)`, `ON ERROR RESTART`, a regular expression in `INSTR` and the other version 8 forms of commands MMB4M has.
- `COLOUR MAP`, `REFRESH` and `WII` are commands only under the PicoMite's `-s`.

Built from MMBasic for Linux 0.8 alpha 2, commit `b304db9`.

## 0.3.0

This version brings the Mac a large step closer to MMBasic version 8 on the PicoMite and the Colour Maximite 2. Hardware commands stop with `Not supported on this platform`. Programs run faster.

### Changes that can affect your programs

- `-2^2` gives `-4`.
- `/*` and `*/` must stand at the start of a line.
- `MM.ERRMSG$` holds only the message. The line number is in `MM.ERRLINE`.
- `UCASE$` and `LCASE$` take one argument.
- Under `-s CMM2` Enter gives `INKEY$` a `CHR$(13)` and a `CHR$(10)`, under the PicoMite devices a `CHR$(13)`. `OPTION CRLF` changes it.
- Options and the command history are kept in `~/.config/mmbasic`.

### Hardware

`I2C`, `SPI`, `PWM`, `SETPIN pin, AIN`, `OPTION LCDPANEL` and the other hardware commands stop with an error your program can trap.

```basic
ON ERROR SKIP
I2C OPEN 100, 1000
IF MM.ERRNO THEN PRINT MM.ERRMSG$
```

`CC`, `LCD`, `PIO` and the other words only one machine has are commands only under that machine's `-s`.

### New

- `REDIM PRESERVE` changes the size of an array and keeps its contents.

  ```basic
  DIM a(10)
  REDIM PRESERVE a(20)
  ```

- `OPTION AUTORUN ON` runs `AUTORUN.BAS` from `~/.config/mmbasic` when you start `mmbasic` without a program.
- `DATE$ =` and `TIME$ =` set the date and time.
- `OPTION DEFAULT COLOURS`, `LOGGING`, `TIMEZONE`, `KEYBOARD` and many other options version 8 programs set are accepted.
- `MM.INFO` knows the version 8 values, among them `PROGRAM`, `LINES` and `MINHEAP`.
- `LIST COLLISIONS` and `LIST PROFILE CSV`.

### Fixes

- A function key containing `;` or `#` keeps its full text after a restart.
- `EDIT` with GNU nano opens without error messages.

Built from MMBasic for Linux 0.8 alpha 2, commit `b304db9`.

## 0.2.3

Built from MMBasic for Linux 0.8 alpha 2, branch `main`, commit `b304db9`. Fixes defects that the PicoMite no longer has and some of MMB4M's own; five of them ended the program. Programs run up to six times as fast on a Mac with Apple Silicon and can be given more than 128 MB of memory.

- The environment variable `MMB4L_HEAP_SIZE` sets the memory for variables, arrays and strings in KB, up to 2047 MB: `MMB4L_HEAP_SIZE=524288 mmbasic` gives a program 512 MB. The default stays 128 MB. From MMBasic for Linux 0.8 alpha 2
- `ERROR "50% done"` shows its text as written; `%`, `$`, `@`, `|` and `&` in it are no longer read as placeholders. From MMBasic for Linux 0.8 alpha 2
- `LOG` of a string variable no longer changes the variable. From MMBasic for Linux 0.8 alpha 2
- Text printed into a graphics window under `OPTION CONSOLE SCREEN` or `BOTH` stays inside it: it scrolls at the bottom edge, and a cursor position outside the window moves to its edge. From MMBasic for Linux 0.8 alpha 2
- A key typed into a graphics window follows the active keyboard layout instead of a British one. `ä`, `ö` and `ü` become `a`, `o` and `u`; other characters beyond ASCII are left out. From MMBasic for Linux 0.8 alpha 2
- Under `-s GameMite`, `PRINT` reaches the terminal as well as the window, as under the other simulated devices. Found in MMB4M 0.2.2
- `GRAPHICS WINDOW` for a surface that exists, such as surface 0 under `-s CMM2`, stops with `Graphics surface already exists`. Found in MMB4M 0.2.2
- `LGETSTR$` of 255 characters no longer overwrites the byte after its result, which could belong to another array. From PicoMite, commit 3654b6e
- `MEMORY` shows the right percentage above 43 MB in use. Found in MMB4M 0.2.2
- `MATH SLICE` and `MATH INSERT` between a float and an integer array convert each value as `LET` does, and stop with `One index must be omitted` when no index is left out. From PicoMite, commits ce4a6d6 and 9749c83
- `MATH ADD`, `MATH POWER` and `MATH WINDOW` round correctly into an integer array. `MATH WINDOW` maps values that are all equal to the lower end instead of giving `NAN`, and refuses a constant as its min or max variable. From PicoMite, commits 9749c83 and d4deef9
- `MATH(C_ADD ...)` and the other complex functions stop with `Argument count` when an argument is missing, and so does `MATH FFT MAGNITUDE` with one array. `MATH FFT` and `MATH FFT INVERSE` take only a complex array of 2 x n. From PicoMite, commits c1a5645 and 9749c83
- `MATH RANDOMIZE 0` seeds the generator, `MATH RANDOMIZE` without a seed no longer stops with `Number out of bounds`, and seeds go up to 4294967295. A seed gives the standard Mersenne Twister sequence, which differs from earlier versions. From PicoMite, commits 4861a1a, 9749c83 and 2643d10
- `MATH(CRC8)` and `MATH(CRC32)` apply the end mask after reflecting, as `CRC12` and `CRC16` do. From PicoMite, commit 51f0927
- `MATH AES128` and `MATH(BASE64)` stop with an error when the result does not fit the output string's `LENGTH`, instead of writing over the next elements of a string array. From PicoMite, commit 51a1a57
- `MATH SHIFT` stops with `Syntax` for a fourth argument other than `U`, and `MATH SINC` stops with fewer than 2 points. From PicoMite, commit d4deef9
- `JSON$` finds a path that starts or ends with an index, such as `b.c[1]` or `[0]`. A key or index too long stops with `Invalid JSON path`, a string value over 255 characters with `String too long`. From PicoMite, commit 9749c83
- `TRIM$(s$, " ", "r")` accepts the side in lower case. From PicoMite, commit 1ee2feb
- `STR2BIN` of a string longer than 8 characters stops with `String length`. From PicoMite, commit 748fdc4
- `FORMAT$` with more than one `%`, such as `"%g%g"`, stops with `Only one format specifier (%) allowed`. From PicoMite, commit 4502031
- `LONGSTRING LOAD` copies no more than its string instead of writing over the arrays after it, and a negative count in `LONGSTRING LEFT`, `RIGHT`, `MID` or `LOAD` stops with an error. `LONGSTRING MID` with a very large count takes the rest of the string. From PicoMite, commit 8d44510
- `TAB()` in `PRINT #n` counts the columns of that file or serial port, not the terminal's. From PicoMite, commit 753ace5
- `ON ERROR SKIP` counts only the statements of its own level, so a FUNCTION called on the next line no longer uses it up. After a program that ended with `ON ERROR IGNORE`, errors at the prompt are shown again. From PicoMite, commit 74f8f23
- A `DO` loop in a recursive SUB or FUNCTION no longer stops with `LOOP without a matching DO`. From PicoMite, commit 74f8f23
- An assignment with a comparison inside its brackets, such as `a(CHOICE(k = 1, 1, 2)) = 5`, works, also with `MID$()`, `LMID()`, `BYTE()`, `BIT()` and `FLAG()` on the left. From PicoMite, commit ad5caaf
- A SUB called with its arguments in brackets ends at the closing bracket: text after it, as in `Two (1), 2` or `sub(args);`, stops with `Unexpected text` instead of being dropped. From PicoMite, commit 54c2de4
- `RESTORE` takes an expression, such as `RESTORE ln%(1)` or a FUNCTION, as a line number or a label. A label now wins over a variable of the same name without a suffix, and text after a label is an error. From PicoMite, commit 30b1503
- After a program stopped inside a SUB or FUNCTION, a call typed at the prompt starts afresh instead of failing with `already declared`, and `CONTINUE` after CTRL-C in a SUB goes on with the SUB's own variables. From PicoMite, commits b98e203 and fabae0a
- A `FOR` or `DO` after the `THEN` or `ELSE` of a single-line `IF` no longer breaks the loop around it. From PicoMite, commit 953a4f4
- `CHOICE()` treats any condition other than 0, such as 0.5, as true. From PicoMite, commit 0fc20e2
- Integers far apart compare correctly, such as `&H7FFFFFFFFFFFFFFF > -1`. From PicoMite, commit 4d42516
- A FUNCTION call as a coordinate of `CIRCLE`, `BOX`, `RBOX`, `LINE`, `PIXEL`, `TRIANGLE` or `POLYGON`, such as `CIRCLE mean(xs()), 50, 10`, works. From PicoMite, commit 4848185
- `DIM ... LENGTH` takes a comparison inside its brackets, such as `LENGTH CHOICE(wide = 1, 8, 4)`. From PicoMite, commit c016053
- `LINE PLOT` stops at the end of its array instead of drawing from the memory after it. From PicoMite, commit 49ca0ac
- `BLIT RESIZE` and `IMAGE RESIZE_FAST` put every pixel in its place; at most scales the block edges were one pixel off. From PicoMite, commit f9fc53c
- `PLAY SOUND` reads a string variable such as `l$` or `o$` as its value, not as the letter `L` or `O`, and under the PicoMite simulations so do `FRAMEBUFFER` and `BLIT` with `l$` and `f$`. From PicoMite, commit de2bde3
- `PLAY WAV`, `PLAY FLAC` and `PLAY EFFECT` refuse a file of more than two channels, and `PLAY MODFILE` refuses a damaged MOD with `Load failed`. From PicoMite, commit 1da5d48
- `LOAD PNG` stops with `Invalid image format` or `Image too large` for a file that is not a PNG or is too wide. From PicoMite, commit 1da5d48
- Programs run up to six times as fast on a Mac with Apple Silicon. Found in MMB4M 0.2.2

## 0.2.2, 2026-10-22

Fixes defects that the PicoMite, the Colour Maximite 2 or MMBasic for Windows no longer have, and some of MMB4M's own. Five of them ended the program (`FORMAT$` with a wide field or `%ls`, `CIRCLE`'s array form with a width over 100, a long `OPTION F12`, an undeclared variable under `OPTION DEFAULT NONE`), one emptied a file (`COPY` from a folder), and one stopped a game that ran on 0.1 (`MEMORY COPY` with `PEEK()` as its first argument).

- `MEMORY COPY` and `MEMORY SET` without a type take a function such as `PEEK()` as their first argument again. Since MMB4M 0.2.0 they said `PEEK is not declared` or ended the program. Found in MMB4M 0.2.1
- A FUNCTION called with a negative argument inside the arguments of `CIRCLE` and the other graphics commands, such as `CIRCLE SX(-24), 100, 10`, is called instead of stopping with `Dimensions`. From Colour Maximite 2 V6.00.00b14
- `#DEFINE` replaces whole names only and leaves string constants alone: `#DEFINE "MAX", "10"` no longer turns `MAXIMUM` into `10IMUM`. From Colour Maximite 2 V6.00.00b14
- `READ` finds `DATA` after a line such as `x = 0 : WHILE x < 1 : x = x + 1 : WEND`. From Colour Maximite 2 V6.00.00b14
- Range errors show 64-bit values in full: `CHR$(4294967297)` says `4294967297 is invalid` instead of `1 is invalid`. The baud rate of `OPEN "COM..."`, `SORT` of a variable that is no array and `POLYGON`'s colour range show the right numbers too. From PicoMite, commit 6aa8870
- The array forms of `BOX`, `RBOX`, `CIRCLE`, `PIXEL`, `LINE` and `TRIANGLE` stop with an error on a colour or a width out of range. `LINE`'s array form draws nothing for a width of 0, where it drew 2 pixels. From PicoMite, commit 6aa8870
- `MATH(LOG10)` of 0 or of a negative number stops with `Divide by zero` or `Negative argument`, as `LOG()` does, instead of giving `-INF` or `NAN`. From PicoMite, commit 6aa8870
- `STATIC s$ LENGTH 10 = "abc"` works. It stopped with `Incompatible types in expression`. From PicoMite, commit 74ed383
- `MATH(CROSSING)` returns the index as the array numbers it, so it counts from 1 under `OPTION BASE 1`. From PicoMite, commit ec27921
- `FORMAT$` takes a width of at most 250 and a precision of at most 30, and reads `%ls` and `%ln` as `%f`. From PicoMite, commit 6aa8870
- `TRACE` and `TRACE LIST` show the right line number for a line whose string holds a `|`, and `LIST PROFILE` lists such a line whole. Found in MMB4M 0.2.1
- `COPY` from a folder stops with `Is a directory` and leaves the destination file as it was. From PicoMite, commit 6aa8870
- The `LONGSTRING` commands, `LLEN`, `LGETBYTE`, `LGETSTR$`, `LINSTR` and `LCOMPARE` stop with `Syntax` for an element of an array, such as `a%(4)`, instead of working on memory from that element on. From PicoMite, commit 6aa8870
- A shift by a negative count, such as `1 << -1`, stops with `Negative shift`. From Colour Maximite 2 V6.00.00b14
- `MATH INTERPOLATE` takes integer and float arrays in any mix. It said `Arrays must be different`. From MMBasic for Windows, commit b1a0586
- `OPEN`, `COPY`, `KILL` and the other commands that take a file name evaluate its expression once. From PicoMite, commit 6aa8870
- `LOC` and `LOF` give positions and sizes past 4 GB in full. From Colour Maximite 2 V6.00.00b14
- `SEEK` takes a position past 4 GB as it is, where it cut it to 32 bits and landed somewhere else. Found in MMB4M 0.2.1
- A file name with `%` or `$` in an error message is shown as it is: `RUN "a%b"` showed `a0b.bas`. From PicoMite, commit 6aa8870
- `OPTION F1` to `F12` take at most 64 characters and say `String too long` for more. A longer text overwrote the next key. From PicoMite, commit 6aa8870
- Under `OPTION DEFAULT NONE` a variable used without `DIM`, as in `a = 1`, stops with `Variable type not specified`, the message `DIM` gives there. It ended the program. Found in MMB4M 0.2.0
- `MATH SCALE` from an integer array into an integer array cuts the fraction off, as the PicoMite and the Colour Maximite 2 do: a scale of 0.5 makes 31 into 15, where it gave 16. From PicoMite, commit 6aa8870

## 0.2.1, 2026-10-03

Fixes defects that the PicoMite, the Colour Maximite 2 or MMBasic for Windows no longer have, and defects that only a Mac shows. Three of them ended the program (`LGETSTR$` past the end, `MATH C_DIV` by 0 on an Intel Mac, `MATH V_PRINT` of very large numbers), one emptied a file (`COPY` onto itself), and one changed the letters of a string when a program was loaded (`PRINT "Grüße"` printed `GrC<C e`).

- `LGETSTR$` with a start beyond the end of the long string returns an empty string instead of crashing. From PicoMite V6.04.00RC2, commit ee680d4
- `JSON$` reads only as far as the long string's length. From PicoMite V6.04.00RC2, commit ee680d4
- `LONGSTRING TRIM` can remove the whole string, or nothing with a count of 0. From PicoMite V6.04.00RC2, commit ee680d4
- `COPY` of a file onto itself, also under another spelling or through a link, raises `Source and destination are the same` and leaves the file alone. It emptied the file. From PicoMite V6.04.00RC2, commit ee680d4
- Integer `^` takes at most 64 steps, where `1^1000000000000` ran for minutes. From PicoMite V6.04.00RC2, commit ee680d4
- `MATH C_XOR` and `C_OR` on integer arrays compute XOR and OR instead of AND. From PicoMite V6.04.00RC2, commit ee680d4
- `MATH SCALE` into an integer array rounds only the result of a fractional scale, so 0.5 halves the numbers. It rounded the scale first, so 0.5 left them unchanged. From PicoMite V6.04.00RC2, commit ee680d4
- `MATH C_DIV` of integer arrays by 0 raises `Divide by zero`, as `\` does. On an Intel Mac it ended the program. Found in MMB4M 0.2.0
- `MATH Q_CREATE` and `MATH SENSORFUSION` take and give angles in degrees under `OPTION ANGLE DEGREES`, and `MATH SENSORFUSION MADGWICK` no longer sticks at NaN at rest. From PicoMite V6.04.00RC2, commit ee680d4
- `MATH(CRC12)` returns 12 bits. From PicoMite V6.04.00RC2, commit ee680d4
- `MATH(CROSSING)` finds a crossing near the end of the array. From PicoMite V6.04.00RC2, commit ee680d4
- `EPOCH()` refuses a minute of 60 or more with `Invalid time`. It rolled it over into the next hour. From PicoMite V6.04.00RC2, commit ee680d4
- `STATIC` variables of different SUBs are kept apart, and apart from a global of the same name. `c` in `SUB ab` and `bc` in `SUB a` were one variable. `LIST VARIABLES` shows a static as the SUB's name, a dot and the variable's name, and lists a `LOCAL` of a recursion once for each level. From PicoMite V6.04.00RC2, commit ee680d4
- `TAB(n)` puts the next character in column `n` instead of one column further, also after the tab of a comma and after a letter such as `é`. From PicoMite V6.04.00RC2, commit ee680d4, UTF-8 for the Mac
- `INPUT` prints a prompt that is an expression, such as `"Name" + ":"`, as its value. From PicoMite V6.04.00RC2, commit ee680d4
- `END` with a FUNCTION as its exit code runs the FUNCTION once. It ran twice since MMB4M 0.2.0
- A `FOR` loop finds its own `NEXT` when an inner loop's variable contains its name, as `row` and `nrow` do, and `NEXT` without a variable in a recursive SUB steps the loop of the call it is in. From PicoMite V6.04.00RC2, commit ee680d4
- An element of an array parameter, passed to a SUB that takes the other kind of number, arrives as that element instead of the array's first. From PicoMite V6.04.00RC2, commit ee680d4
- A float becomes the nearest integer, half away from zero. Above 8388607 it was cut, so `a% = 10000000.6` gave 10000000. From PicoMite V6.04.00RC2, commit ee680d4
- `TRIANGLE` with arrays takes a single colour. It stopped with `Dimensions`. From PicoMite V6.04.00RC2, commit ee680d4
- `MATH V_PRINT` and the other `MATH` output no longer end the program on the smallest integer or a float of 1E16 or more. Found in MMB4M 0.2.0
- `MATH PID INIT` refuses a `LOCAL` array with `Must be a global variable`. The controller kept writing to it after the SUB had returned. From PicoMite V7.0.00b4, commit 57b74f8
- `DIR$()` with a FUNCTION in its argument works. It stopped with an internal fault. Found in MMB4M 0.2.0
- A string constant or a quoted `DATA` item keeps letters such as `ä`, `é` or `ß` when a program is loaded, as a Mac editor saves them in UTF-8. `PRINT "äöü"` printed `C$C6C<`. Found in MMB4M 0.2.0

## 0.2.0, 2026-10-01

MMB4M 0.2 adds many commands from the PicoMite V6.04 and raises most of its limits to those of MMBasic for Windows. Programs now have 128 MB for variables, arrays and strings instead of 1 MB, and an array can have more than 32767 elements per dimension. Memory is managed differently, so string handling and SUB calls stay fast when a program holds large arrays. New commands include `BIT()` and `BYTE()`, `DO UNTIL`, `TRIM$`, commands that work on whole arrays, AES encryption, base64, `SAVE DATA` and `LOAD DATA`, and PID controllers. `MID$` as a statement, `TIMER`, `END` and `BOUND` now work as on the PicoMite and so differently from 0.1. Calling a `CSUB` stops with a clear error message.

- `BIT(x%, n)` reads and sets single bits of an integer, `BYTE(s$, n)` single bytes of a string, and `FLAG(n)`, `FLAGS` and `MM.FLAGS` hold 64 flags for the whole program. `PEEK(BP a%)`, `PEEK(SP a%)` and `PEEK(WP a%)` read a byte, short or word and move `a%` past it. From PicoMite V6.04.00RC2, commit c655589
- Arrays take bounds up to 2147483647 per dimension instead of 32767, as on the PicoMite RP2350, the Colour Maximite 2 and MMBasic for Windows. Each variable's entry in the variable table grows from 64 to 80 bytes, so offsets read with `PEEK(VARTBL)` and `PEEK(VARHEADER)` move
- The capacities of MMBasic for Windows: 128 MB for variables, arrays and strings instead of 1 MB, 1 MB of program instead of 512 KB, 2048 variables, 128 nested `FOR` and `DO` loops each, 128 open files, and 10 sprite layers. `FILES` lists 2048 entries, as on the Colour Maximite 2
- String operations and `SUB` calls no longer slow down beside large arrays: temporary memory is taken from the bottom of the heap, as on the PicoMite. 20000 `STR$()` beside a 96 MB array take 13 ms instead of 10 s. A string parameter or a `LOCAL` variable still costs time there. From PicoMite V6.04.00RC2, commit ee680d4
- A program takes 256 `#DEFINE` lines, as the limit says; it used to stop at 126 with `Out of temporary memory buffers`. Found in MMB4M 0.1.3; the defect is in MMB4L v0.8-alpha.1, commit 8e98d84
- `MID$(a$, n, m) = b$` replaces `m` characters with all of `b$` and changes the length of `a$`, as on the PicoMite and the Colour Maximite 2; before, only `m` characters of `b$` went in. A length of 0 inserts. The error for a length beyond the string now names 0 as its lower end. From PicoMite V6.04.00RC2, commit c655589
- `TIMER` is a float in milliseconds with microseconds, as on the PicoMite, the Colour Maximite 2 and MMBasic for Windows; it used to be whole milliseconds. From PicoMite V6.04.00RC2, commit c655589
- `END cmd$` runs `cmd$` as though typed at the prompt once the program has ended, a `SUB MM.END` runs whenever the program ends, and `END NOEND` skips it. `END exitcode` still sets the exit code. From PicoMite V6.04.00RC2, commit c655589
- `BOUND` on a dimension the array does not have is an error, `Dimensions`, and on a variable that is not an array `Expected an array`; it used to return 0, which is also a real upper bound under `OPTION BASE 0`. From PicoMite V6.04.00RC2, commit c655589
- `DO UNTIL condition ... LOOP` tests at the top of the loop; it used to raise `DO has an UNTIL test`. From PicoMite V6.04.00RC2, commit c655589
- `MM.ERRLINE` gives the line of the last error, 0 if there is none. From PicoMite V6.04.00RC2, commit c655589
- `TRIM$(s$ [, mask$] [, L|R|B])` removes characters from either end of a string, and `BASE$(base, n [, digits])` writes a number in any base from 2 to 36. From PicoMite V6.04.00RC2, commit c655589; `BASE$` is also on the Colour Maximite 2 and MMBasic for Windows
- `OPTION ESCAPE` makes string constants and quoted `DATA` take escape sequences such as `\n`, `\t`, `\q` for a quote, `\065` and `\&41`, and `MM.ESC` says whether it is set. From PicoMite V6.04.00RC2, commit c655589; `MM.ESC` from the Colour Maximite 2 V6
- `LMID(ls%(), start [, num]) = s$` replaces part of a long string, changing its length, and `LINPUT(ls%(), fnbr, nbr)` reads up to `nbr` bytes of a file into one. From PicoMite V6.04.00RC2, commit c655589
- `MM.INFO` knows `UPTIME`, `VARCNT`, `MAX VARS`, `HEAP` (free bytes), `FREE SPACE`, `DISK SIZE`, `MODIFIED file$`, `SOUND`, `TRACK`, `MODE`, `FAST TIME` and `FONTCOUNT`. From PicoMite V6.04.00RC2, commit c655589; `MODE` as on the Colour Maximite 2, `FAST TIME` and `FONTCOUNT` as in MMBasic for Windows, `FAST TIME` counting nanoseconds here
- `OPTION PROFILING ON` counts how often each command, `SUB` and `FUNCTION` runs and how long the routines take, and `END` prints the report; `LIST PROFILE` then lists each program line with its count and average time. The report from PicoMite V6.04.00RC2, commit c655589; `LIST PROFILE` as on the Colour Maximite 2
- `LOAD file$, R` loads and runs a program, also from inside one, which chains to it; `,C` is accepted and is what loading always does here. `SAVE file$` writes a copy of the program's source, `SAVE DATA` and `LOAD DATA` move bytes between memory and a file, `MEMORY PRINT` and `MEMORY INPUT` between memory and an open file, and `FLUSH #n` writes out a file's buffer. From PicoMite V6.04.00RC2, commit c655589
- A program with `CFUNCTION` blocks, as the Colour Maximite 2 V6 writes them, loads and skips them as it does `CSUB` blocks, instead of stopping with `Unknown command`. `>>>` shifts right keeping the sign, as on the Colour Maximite 2, where `>>` does not, `MM.POS` gives the cursor's column, and a `SUB MM.PROMPT` prints the prompt instead of `> `. From the Colour Maximite 2 5.07 and V6
- Calling a `CSUB` or `CFUNCTION` stops with `Unsupported on current device/platform` instead of `Invalid character: 48`; before, its block of machine code was run as lines of BASIC. Found in MMB4M 0.1.4
- `OPTION MILLISECONDS ON` makes `TIME$` give `HH:MM:SS.mmm`, and `OPTION CONTINUATION LINES ON` makes `LIST` split long lines with ` _` and loading a program join such lines again; it is saved like the other options. From PicoMite V6.04.00RC2, commit c655589
- `SYNC time% [, U|M|S]` sets a repeating clock and `SYNC` waits for its next tick. From PicoMite V6.04.00RC2, commit c655589
- `AUTOSAVE N "file.bas"` takes a program without echoing it. From the Colour Maximite 2 V6
- `MATH CLAMP in(), lo, hi, out()` limits every element, `MATH V_PRINT a%(), HEX` prints in hex, and `MATH SENSORFUSION MADGWICK|MAHONY` fuses accelerometer, gyroscope and magnetometer readings. From PicoMite V6.04.00RC2, commit c655589
- `MATH SINC` smooths or resamples x/y data with a windowed sinc filter, and `MATH(UPSAMPLE in(), out(), infreq, outfreq)` raises the sample rate of a signal. `SINC` from PicoMite V6.04.00RC2, commit c655589; `UPSAMPLE` as in MMBasic for Windows
- `MATH(BASE64 ENCODE|DECODE in, out)` for strings and byte arrays, and `LONGSTRING BASE64 ENCODE|DECODE` for long strings. From PicoMite V6.04.00RC2, commit c655589
- `MATH AES128 ENCRYPT|DECRYPT CBC|ECB|CTR key, in, out [, iv]` encrypts and decrypts strings and byte arrays with AES-128, and `LONGSTRING AES128` does the same for long strings. CBC and CTR put a random initialisation vector in front of the output unless one is given. From PicoMite V6.04.00RC2, commit ee680d4
- `MATH PID INIT`, `START` and `STOP` run up to eight PID controllers in the background, each calling its `SUB` as an interrupt every sample time, and `MATH(PID channel, setpoint, measurement)` updates one. From PicoMite V6.04.00RC2, commit c655589
- `MEMORY PACK` and `MEMORY UNPACK` pack integers into values of 1, 4, 8, 16 or 32 bits and back. From PicoMite V6.04.00RC2, commit c655589
- `ARRAY SET`, `ARRAY ADD`, `ARRAY SLICE` and `ARRAY INSERT` work on number and string arrays; `SLICE` and `INSERT` convert between integer and float. From PicoMite V6.04.00RC2, commit c655589
- `b%() = a%()` copies a whole array into another of the same type and number of elements. From PicoMite V6.04.00RC2, commit c655589
- `mmbasic -h` names every device `-s` can simulate, each by its short form

## 0.1.4, 2026-09-30

Fixes twelve defects: two hangs and crashes, wrong results at the edges of the number range, and names that silently read as zero.

- A program with all ten file numbers open no longer hangs when it ends. Found in MMB4M 0.1.3; the defect is in MMB4L v0.8-alpha.1, commit 8e98d84
- A program just under the 512 KB program memory says `Program too long` instead of crashing or reporting an internal fault. Found in MMB4M 0.1.3; the defect is in MMB4L v0.8-alpha.1, commit 8e98d84
- `MATH M_INVERSE` can be repeated without running out of memory, and inverts a 1x1 array. From PicoMite V6.04.00, commit c994e92
- `MAX(-1E300, -2E300)` is `-1e+300`, and `MIN` likewise; both used to stop at ±3.4e+38. From PicoMite V6.04.00, commit 50c9aa0
- `ABS` accepts floats of 2^63 and more instead of raising `Number too large`. From PicoMite V6.04.00, commit 16d0413
- Infinity and NaN print as `INF`, `-INF` and `NAN` instead of `0e+2147483647`. From PicoMite V6.04.00, commit a40112b
- `INT(1E30)`, `FIX(-1E30)`, NaN and 2^63 raise `Number too large` when turned into an integer instead of giving a wrong number. From PicoMite V6.04.00, commit a40112b; the check on 32-bit values found in MMB4M 0.1.3, a defect in MMB4L v0.8-alpha.1, commit 8e98d84
- `RANDOMIZE` without an argument seeds from the clock instead of being a syntax error. From PicoMite V6.04.00, commit 1457087
- `STATIC` belongs to the SUB it is written in; before, a call to another SUB just above it made the two share the variable, and an interrupt SUB got a second one. From PicoMite V6.04.00, commit b0f448e
- `STATIC` in a routine reached by `GOSUB` outside any SUB raises `Invalid here`, as on the PicoMite. From PicoMite V6.04.00, commit b0f448e
- `MM.FONTHEIGHT`, `MM.FONTWIDTH`, `MM.HPOS`, `MM.VPOS`, `MM.WIDTH` and `MM.HEIGHT` exist, as on the PicoMite and the Colour Maximite 2; they used to be variables worth 0. Names from PicoMite V6.04.00, values as `MM.INFO()` gives them
- `MATH CRC8`, `CRC12`, `CRC16` and `CRC32` honour their reverse-output argument. From PicoMite V6.03.02b2
- `MATH CHI` and `CHI_P` refuse more than 50 degrees of freedom instead of reading past their table, and count them right under `OPTION BASE 1`. From PicoMite V6.03.02b2

## 0.1.3, 2026-09-28

Fixes PLAY TONE, and withdraws two commands that were never finished. Now built from MMBasic for Linux 0.8 alpha 1, branch `main`, commit `8e98d84`.

- `PLAY TONE` plays the right channel, at its own frequency. Before, `PLAY TONE 440, 660` sounded 440 Hz on the left and nothing on the right
- `MM.INFO(CURRENT FUNCTION)` and `LIST CALLS` are gone. Both were unfinished in 0.1.0 to 0.1.2, and upstream withdrew them for this release
- fonts 8 and 9 from the PicoMite
- sound is handed to macOS in blocks of 1024 samples instead of one at a time, upstream's fix against crackling

## 0.1.2, 2026-09-06

Fixes four defects: two crashes, one command that wrote a file it should not, and one refusal that said nothing useful.

- `OPTION SIMULATE` inside a running program no longer faults at the next graphics command
- `MM.INFO$(SDCARD)`, `MM.INFO(CPUSPEED)` and `MM.INFO$(DRIVE)` no longer end the process with a segmentation fault
- `EDIT` after an error at the prompt no longer creates and edits a file called `<PROMPT>`
- `MODE` and `PAGE` name the command line that brings them back: `mmbasic -s CMM2` or `mmbasic -s PicoMiteVGA`

## 0.1.1, 2026-09-05

Fixes reading from the console. In 0.1.0 both commands printed their prompt and then stopped before reading a character.

- `INPUT` and `LINE INPUT` read the console again, instead of failing with `Invalid file number`

## 0.1.0, 2026-09-05

First version, for Apple Silicon and Intel, one zip per architecture holding the single file `mmbasic`. Built from MMBasic for Linux, branch `develop-v0.8-8`, commit `529fded`.

- builds and runs on macOS, Apple Silicon and Intel
- `PATH_MAX` comes from the macOS header, so paths stop at 1024 characters
- serial baud rates above 230400 are gone; macOS does not have them
- `EDIT` opens MMBasic's own editor by default; `OPTION EDITOR` still selects nano, VS Code or any other
- the port's copyright line in the startup banner, under the original three
- the banner, `--version` and `MM.INFO(VERSION)` report the port's own version and `macOS arm64` or `macOS x86_64`
