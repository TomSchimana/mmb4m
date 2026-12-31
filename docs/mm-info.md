# What MMBasic knows about itself

Ask MMBasic for its version, the computer, the running program, files, fonts and the last error.

```basic
PRINT MM.INFO(LINES); " lines of program"
PRINT MM.INFO$(SOUND)
IF MM.INFO(EXISTS "scores.txt") THEN PRINT "There are scores."
```

```text
 3 lines of program
OFF
```

`MM.INFO()` gives numbers and `MM.INFO$()` text. What you ask for stands in the brackets.

## Computer and version

| Ask for | What it gives |
| --- | --- |
| `MM.DEVICE$` | `MMB4M` on a Mac, `MMB4L` on Linux, or the machine after `-s` |
| `MM.INFO$(DEVICE X)` | the real one, also after `-s` |
| `MM.INFO$(ARCH)` | `macOS arm64`, `macOS x86_64`, `Linux x86_64` or `Linux aarch64` |
| `MM.INFO$(PLATFORM)` | the board, after `-s` with `CMM2`, `PicoCalc` or `GameMite` |
| `MM.VER` | the version as a whole number |
| `MM.INFO(VERSION MAJOR)`, `MINOR`, `MICRO` | its parts |
| `MM.INFO(UPTIME)` | seconds since MMBasic started |
| `MM.INFO(PID)`, `MM.INFO(CPUTIME)` | the process, and the time it has used in nanoseconds |
| `MM.INFO$(ENVVAR "HOME")` | a variable of the shell |
| `MM.INFO$(IP ADDRESS)` | the address in your network |

## Program

| Ask for | What it gives |
| --- | --- |
| `MM.CMDLINE$` | the arguments |
| `MM.INFO$(CURRENT)` | the file that runs, with its folder |
| `MM.INFO$(PATH)` | that folder, with `/` at the end |
| `MM.INFO$(LINE)` | the line that runs |
| `MM.INFO(LINES)` | how many lines there are |
| `MM.INFO(CALLDEPTH)` | how deep the calls are nested |
| `MM.INFO(HEAP)` | free memory in bytes |
| `MM.INFO(VARCNT)`, `MM.INFO(MAX VARS)` | variables in use, and how many there can be |
| `MM.INFO$(COMPILE)` | what the [compiler](faster-programs.md) has done |
| `MM.INFO(OPTION TAB)` | the value of an option |
| `MM.INFO(EXITCODE)` | the number behind the last `END` |
| `MM.WATCHDOG` | 1 in an `AUTORUN.BAS` that [`WATCHDOG`](start-by-itself.md#start-again-when-it-hangs) has started again |

## Errors

| Ask for | What it gives |
| --- | --- |
| `MM.ERRNO` | the number of the last error, 0 when there was none |
| `MM.ERRMSG$` | its text |
| `MM.ERRLINE` | its line |
| `MM.INFO$(ERRMSG 2)` | the text of any error number |

Numbers up to 255 come from the system, 256 has no class. For errors of your own take **1024** and above. How to catch them is on [Finding errors](finding-errors.md).

## Files

| Ask for | What it gives |
| --- | --- |
| `MM.INFO(EXISTS "a.txt")` | 1 when there is a file or folder of that name |
| `MM.INFO(EXISTS FILE "a")`, `EXISTS DIR "a"` | the same for one kind |
| `MM.INFO(FILESIZE "a.txt")` | bytes, -1 when it is not there, -2 for a folder |
| `MM.INFO$(MODIFIED "a.txt")` | date and time of the last change |
| `MM.INFO(FREE SPACE)`, `MM.INFO(DISK SIZE)` | bytes on the disk |
| `MM.INFO$(DRIVE)` | the drive, after `-s` |

## Screen and fonts

| Ask for | What it gives |
| --- | --- |
| `MM.HRES`, `MM.VRES` | width and height of what you draw on |
| `MM.INFO(HRES C)`, `MM.INFO(VRES C)` | the terminal in characters |
| `MM.INFO(HPOS)`, `MM.INFO(VPOS)` | where the last `PRINT` ended, in pixels. With ` C` behind it in characters |
| `MM.INFO(FONT)`, `FONTWIDTH`, `FONTHEIGHT` | the current font |
| `MM.INFO(FCOLOUR)`, `MM.INFO(BCOLOUR)` | the colours |
| `MM.INFO(MODE)` | the screen mode, after `-s` |

`MM.FONTWIDTH`, `MM.FONTHEIGHT`, `MM.HPOS`, `MM.VPOS`, `MM.WIDTH`, `MM.HEIGHT` and `MM.POS` are short forms from older programs.

## Sound and devices

| Ask for | What it gives |
| --- | --- |
| `MM.INFO$(SOUND)` | what plays: `OFF`, `TONE`, `TTS`, `WAV` and so on |
| `MM.INFO$(GAMEPAD 1)` | the name of a [controller](controllers.md) |
| `MM.INFO(TCP REQUEST 1)` | whether a [visitor](web-server.md) waits |
| `MM.INFO(MAX CONNECTIONS)` | how many there can be |

`MM.MESSAGE$`, `MM.ADDRESS$` and `MM.TOPIC$` hold the last message of `WEB UDP` and `WEB MQTT`.

`MM.CODE`, `MM.DISPLAY`, `MM.ESC`, `MM.I2C`, `MM.MOUSE`, `MM.ONEWIRE`, `MM.PERSISTENT`, `MM.SUPPLY` and `MM.USB` belong to the boards.
