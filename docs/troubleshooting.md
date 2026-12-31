# Troubleshooting

Find what you see in the left column, and what to do about it beside it.

## It does not start

| You see | Do this |
| --- | --- |
| macOS refuses to open `mmbasic` | `xattr -dr com.apple.quarantine mmbasic`, see [Install](install.md#on-a-mac) |
| `command not found` | open a new terminal, or check that the folder is in `echo $PATH` |
| ``version `GLIBC_2.35' not found`` | your system is older than the download, [build it yourself](building.md) |
| `cannot execute binary file` | the file is for another processor |
| `bad interpreter`, `env: 'mmbasic\r'` | the program file has the line endings of Windows, see [Programs as commands](programs-as-commands.md#how-it-works) |

## A program stops

| Message | Reason |
| --- | --- |
| `Invalid graphics write surface` | nothing to draw on. `GRAPHICS WINDOW` and `GRAPHICS WRITE` come first |
| `Unsupported on current device/platform` | the command needs [`-s` and a machine](compatibility.md#what-belongs-to-one-machine) |
| `Not supported on this platform` | it needs hardware a computer does not have |
| `File not found`, `No such file or directory` | MMBasic looks in the current folder. `FILES` shows what is there |
| `... has the same name` | a variable is called like one of your `SUB`s or `FUNCTION`s |
| `Sound output in use` | `PLAY STOP` first |

More on messages and how to follow a program is on [Finding errors](finding-errors.md).

## Something looks wrong

| You see | Do this |
| --- | --- |
| nothing in the window | is `GRAPHICS WRITE` set to it? Does the program end at once? A `DO : PAUSE 10 : LOOP UNTIL INKEY$ <> ""` keeps it open |
| the picture flickers | draw into a [buffer](graphics.md#draw-where-nobody-sees-it) |
| the text of a program is in the terminal, not in the window | use `TEXT`, or put `OPTION CONSOLE BOTH` into the program |
| odd letters where boxes should be | put `OPTION CODEPAGE CMM2` at the top of the program |
| the window is too small | give `GRAPHICS WINDOW` a scale |
| random numbers are the same each time | `RANDOMIZE` at the start of the program |
| the terminal stays coloured or without a cursor | `reset` in the shell |

## Something does not react

| You see | Do this |
| --- | --- |
| no sound | `OPTION LIST` at the prompt. `Audio Off` there? `OPTION AUDIO ON` |
| the function keys do nothing | on a Mac hold `fn`, see [The editor](editor.md#the-keys) |
| a controller is not found | connect it before the program starts, see [Controllers](controllers.md#when-it-is-not-found) |
| a serial port is refused on Linux | you are not in its group, see [Serial ports](printing-and-serial.md#serial-ports) |
| a web page cannot be reached from another computer | the firewall, or the wrong address. `PRINT MM.INFO$(IP ADDRESS)` |

## Begin afresh

`OPTION RESET ALL` brings every option back. If MMBasic does not even start with your options, move `mmbasic.options` out of [its folder](your-files.md).

Nothing here fits? [Report it](known-issues.md#report-a-problem).
