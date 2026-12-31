# All commands

Every command in one place, grouped by what you want to do, with a line on what it is for.

The full syntax is in the [manuals](manuals.md), and at the prompt [`HELP`](running.md#look-something-up) shows it. Functions have [a page of their own](functions.md).

## Variables and data

| Command | What it does |
| --- | --- |
| `DIM` | makes variables and arrays, with type and first value. See [Variables](variables.md) |
| `LOCAL`, `STATIC` | variables of one `SUB`. A static one keeps its value |
| `CONST` | a value that never changes |
| `LET` | sets a variable, and may be left out |
| `INC` | adds to a number or a text |
| `CAT` | adds to a text |
| `ERASE`, `REDIM` | removes a variable, changes the size of an array |
| `TYPE`, `END TYPE` | describes a [record](records.md) |
| `STRUCT` | copies, sorts, searches, loads and saves records |
| `DATA`, `READ`, `RESTORE` | values in the program and how to read them |
| `VAR SAVE`, `RESTORE`, `CLEAR` | keeps variables for the next start |
| `SAVE CONTEXT`, `LOAD CONTEXT` | puts all variables aside and brings them back |
| `BIT(`, `BYTE(`, `MID$(` | changes one part of a variable, on the left of `=`. `LMID(` does it for a long string |
| `FLAG(`, `FLAGS` | 64 switches in one number |

## Arrays and calculation

| Command | What it does |
| --- | --- |
| `ARRAY SET`, `ADD`, `INSERT`, `SLICE` | works on whole [arrays](arrays.md) |
| `SORT` | sorts an array, and tells the old places if you want |
| `MATH` | adds, scales, multiplies matrices, turns vectors, FFT, statistics, random numbers and more |
| `RANDOMIZE` | begins a new row of random numbers |
| `NN` | runs a small neural network |
| `LONGSTRING` | text of more than 255 characters: `APPEND`, `COPY`, `MID`, `REPLACE`, `TRIM`, `PRINT` and others |

## Decisions and loops

| Command | What it does |
| --- | --- |
| `IF`, `ELSEIF`, `ELSE`, `ENDIF` | [decides](decisions-and-loops.md) |
| `SELECT CASE`, `CASE`, `CASE ELSE`, `END SELECT` | decides between many |
| `FOR`, `NEXT` | counts |
| `DO`, `LOOP`, `WHILE`, `UNTIL`, `WEND` | repeats |
| `EXIT DO`, `EXIT FOR` | leaves a loop |
| `CONTINUE DO`, `CONTINUE FOR` | goes to the next round |
| `GOTO`, `GOSUB`, `RETURN` | jumps to a label, for old programs |

## Subroutines and parts of a program

| Command | What it does |
| --- | --- |
| `SUB`, `END SUB`, `EXIT SUB` | your own [command](subs-and-functions.md) |
| `FUNCTION`, `END FUNCTION`, `EXIT FUNCTION` | your own function |
| `CALL` | calls one whose name is in a string |
| `EXECUTE` | runs a string as a line of program |
| `#INCLUDE`, `#DEFINE` | puts a file in, replaces a word before the start |
| `LIBRARY` | [subroutines for every program](libraries.md) |
| `THREAD` | runs a `SUB` beside the main program |
| `CSUB`, `CFUNCTION` | code for a machine's processor, which is only skipped here |

## Run, stop and find errors

| Command | What it does |
| --- | --- |
| `RUN`, `CHAIN` | starts a program, or goes on with one and keeps the variables |
| `END`, `QUIT` | ends the program, leaves MMBasic. Both take an exit code |
| `ON ERROR SKIP`, `IGNORE`, `ABORT`, `CLEAR` | what happens [at an error](finding-errors.md) |
| `ERROR` | raises an error of your own |
| `TRACE`, `TRON`, `TROFF` | shows the lines that run |
| `BREAKPOINT`, `MMDEBUG` | stops where you want, prints only while you search |
| `LOG` | writes to the log |
| `WATCHDOG` | starts MMBasic and [`AUTORUN.BAS`](start-by-itself.md#start-again-when-it-hangs) again when the program hangs |
| `CPU RESTART`, `CPU SLEEP` | begins MMBasic afresh, waits |

## Text in the terminal

| Command | What it does |
| --- | --- |
| `PRINT`, `?` | writes |
| `INPUT`, `LINE INPUT` | asks for [values or a line](keyboard-and-mouse.md) |
| `CONSOLE` | colour, place, size and title of [the terminal](terminal.md) |
| `FRAME` | panels and boxes |
| `CURSOR` | shows or hides the cursor |
| `SETTITLE` | the title of the terminal window |

## Windows and drawing

| Command | What it does |
| --- | --- |
| `GRAPHICS` | [windows and buffers](graphics.md): `WINDOW`, `BUFFER`, `WRITE`, `COPY`, `CLS`, `TITLE`, `LIST`, `DESTROY` |
| `CLS` | clears |
| `COLOUR`, `COLOR` | sets the drawing and the background colour |
| `LINE`, `BOX`, `RBOX`, `CIRCLE`, `ARC`, `TRIANGLE`, `POLYGON`, `BEZIER`, `PIXEL` | [shapes](drawing.md) |
| `FILL` | fills an area with colour |
| `TEXT`, `FONT`, `DEFINEFONT` | [text in a window](text-and-fonts.md) |
| `TURTLE` | draws with [a pen that you steer](turtle-and-3d.md) |
| `DRAW3D` | solid bodies |
| `RAY` | the view through a maze |
| `MANDELBROT` | draws the Mandelbrot set |
| `GUI` | [buttons and controls](window-controls.md) |
| `KEYBOARD` | a keyboard in the window |

## Pictures and figures

| Command | What it does |
| --- | --- |
| `LOAD PNG`, `JPG`, `GIF`, `IMAGE`, `FONT` | loads [a picture](images.md) or a font |
| `SAVE PNG`, `JPG`, `IMAGE` | saves what is drawn |
| `IMAGE` | resizes, turns and slants |
| `BLIT` | copies an area |
| `SPRITE` | [figures](sprites.md) that move over a background |
| `TILEMAP` | [a world made of tiles](tile-maps.md) |

## Screen of a machine

These need `-s`, see [Compatibility](compatibility.md). `WII`, `CAMERA`, `LCD`, `KEYPAD`, `RTC`, `PIO`, `CAN`, `DAC` and other names of a single board are commands only with its `-s`, too.

| Command | What it does |
| --- | --- |
| `MODE`, `RESOLUTION` | size and colours of the screen |
| `PAGE` | pages of a Colour Maximite 2 |
| `FRAMEBUFFER` | the buffers of both machines |
| `MAP`, `TILE` | changes colours, colours tiles |

## Sound

| Command | What it does |
| --- | --- |
| `PLAY` | [tones, files and instruments](sound.md): `TONE`, `SOUND`, `WAV`, `MP3`, `FLAC`, `MODFILE`, `MIDI`, `BBC`, `OPL` and others |
| `PLAY TTS` | [speaks](speech.md) |

## Files

| Command | What it does |
| --- | --- |
| `OPEN`, `CLOSE`, `SEEK`, `FLUSH` | [reads and writes](files.md) |
| `FILES`, `CHDIR`, `MKDIR`, `RMDIR` | folders |
| `DRIVE` | the drive of a machine, with `-s` |
| `COPY`, `RENAME`, `KILL`, `MKFILE` | files |
| `FM` | [the file manager](running.md#the-file-manager) |
| `LOAD DATA`, `SAVE DATA` | a piece of memory |
| `SQL` | [a database](databases.md) |
| `XMODEM`, `ZMODEM` | [sends and receives](moving-programs.md) over a cable |

## Time and events

| Command | What it does |
| --- | --- |
| `PAUSE` | waits, in milliseconds |
| `TIMER =`, `DATE$ =`, `TIME$ =` | sets a clock of MMBasic. See [Dates and time](dates-and-time.md) |
| `SETTICK` | calls a `SUB` again and again |
| `ON KEY` | calls a `SUB` at a key |
| `IRETURN` | the end of an old interrupt |
| `SYNC` | keeps an exact rhythm |

## Devices and system

| Command | What it does |
| --- | --- |
| `DEVICE GAMEPAD` | [controllers](controllers.md) |
| `CONTROLLER`, `MOUSE` | the same as on the machines |
| `SYSTEM`, `SETENV` | [the shell](shell.md) |
| `WEB` | [the network](network.md) |
| `GIT` | [GitHub](git.md) |
| `LOCATION`, `ASTRO`, `STAR`, `SLEW` | a place on earth, and what stands in its sky |
| `OPTION` | [settings](options.md) |
| `POKE`, `MEMORY` | writes, copies and packs memory |
| `FLASH`, `RAM` | slots for programs and pictures |

## At the prompt

| Command | What it does |
| --- | --- |
| `EDIT`, `LIST`, `LOAD`, `SAVE`, `NEW` | [the current program](running.md) |
| `AUTOSAVE` | takes a program you paste |
| `HELP` | looks something up |
| `CLEAR` | forgets the variables |
| `CALC` | calculates |
| `REM`, `'` | a remark |

## Hardware of the boards

`ADC`, `BITSTREAM`, `BLUETOOTH`, `HUMID`, `I2C`, `I2C2`, `INTERRUPT`, `IR`, `ONEWIRE`, `PIN(`, `PORT(`, `PULSE`, `PWM`, `SERVO`, `SETPIN`, `SPI`, `SPI2`, `STEPPER`, `TEMPR START`, `TMC22XX`, `UPDATE FIRMWARE` and `WS2812` are known and stop with `Not supported on this platform`. `GAMEPAD` is there as [`DEVICE GAMEPAD`](controllers.md). See [Differences](differences.md#hardware).
