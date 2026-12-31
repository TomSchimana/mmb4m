# MMBasic for MacOS (MMB4M)

MMB4M runs MMBasic, the BASIC of the Colour Maximite 2 and the PicoMite, on your Mac. You write a program in its editor or your own, run it in the terminal, and draw in a window. You can run programs written for the two machines here too.

MMBasic is the work of Geoff Graham and Peter Mather. Thomas Hugo Williams brought it to Linux as [MMBasic for Linux](https://github.com/thwill1000/mmb4l), and MMB4M builds on that.

> **You're on Linux?** The official MMBasic for Linux is [MMB4L](https://github.com/thwill1000/mmb4l) by Thomas Hugo Williams. MMB4M is the edge version with the newest from version 8, and **unsupported** because it isn't the official one.

## Where it stands

This is version 0.9.6. It's close to version 8 of MMBasic, the current one on the PicoMite and the Colour Maximite 2.

The [changelog](CHANGELOG.md) says what's new, the [roadmap](ROADMAP.md) what comes next, and [known problems](docs/known-issues.md) what to look out for.

## Install

### On a Mac

With [Homebrew](https://brew.sh):

```sh
brew tap TomSchimana/mmbasic
brew install mmbasic
```

By hand, download the zip for your Mac from the [latest release](https://github.com/TomSchimana/mmb4m/releases/latest):

- `mmb4m-0.9.6-macos-arm64.zip` for Apple Silicon, any Mac with an M-series chip
- `mmb4m-0.9.6-macos-x86_64.zip` for an Intel Mac with macOS 11 or later

macOS blocks the downloaded program at first. Unblock it once per download, in the folder you unzipped it to:

```sh
xattr -dr com.apple.quarantine mmbasic
./mmbasic
```

<a id="on-linux-experimental"></a>

### On Linux

Download the archive for your computer from the [latest release](https://github.com/TomSchimana/mmb4m/releases/latest):

- `mmb4m-0.9.6-linux-x86_64-glibc-2.35.tgz` for Intel and AMD processors
- `mmb4m-0.9.6-linux-aarch64-glibc-2.35.tgz` for 64-bit ARM, such as a Raspberry Pi

There's nothing else to install, SDL2 is built in. Your system needs glibc 2.35 or newer, as in Ubuntu 22.04, Debian 12 and Raspberry Pi OS 12. `ldd --version` shows yours.

```sh
tar xzf mmb4m-0.9.6-linux-x86_64-glibc-2.35.tgz
cd mmb4m-0.9.6-linux-x86_64-glibc-2.35
./mmbasic
```

### Then

`mmbasic --help` shows how to start it, `mmbasic --status` what is set, and [Install](docs/install.md) how to start it from any folder.

## Your first program

Start `mmbasic` and type `EDIT "hello.bas"` at the prompt. MMBasic's own editor opens, with the keys you know from both machines. Type this:

```basic
GRAPHICS WINDOW 0, 640, 480
GRAPHICS WRITE 0
CIRCLE 320, 240, 100, 1, 1, RGB(RED), RGB(YELLOW)
PRINT "Press a key"
DO : LOOP WHILE INKEY$ = ""
```

F2 saves and runs it, F1 only saves. Ctrl-C stops a running program, and `QUIT` leaves MMBasic. [Your first program](docs/first-program.md) goes on from here with a small game.

From the terminal you start a program directly:

```sh
mmbasic hello.bas         # run and exit
mmbasic -i hello.bas      # run, then stay at the prompt
```

## Programs written for another machine

A program that calculates, prints or works with files needs nothing special. One that uses the screen, with `MODE`, `PAGE` or `FRAMEBUFFER`, needs `-s` and the machine it was written for:

| Written for | Start it with | What comes back |
| --- | --- | --- |
| Colour Maximite 2 | `mmbasic -s CMM2 prog.bas` | `MODE`, `PAGE`, `FRAMEBUFFER`, the controllers. See [Colour Maximite 2 programs](docs/cmm2.md) |
| PicoMite with a VGA screen | `mmbasic -s PicoMiteVGA prog.bas`, with USB `-s PicoMiteVGAUSB` | `MODE`, `FRAMEBUFFER`. See [PicoMite programs](docs/picomite.md) |
| PicoMite with an HDMI screen | `mmbasic -s PicoMiteHDMI prog.bas` | the same, in its modes and colours, and `RESOLUTION` up to 1280 by 720 |
| PicoCalc | `mmbasic -s PicoCalc prog.bas` | its screen, `FRAMEBUFFER` |
| Game*Mite | `mmbasic -s GameMite prog.bas` | its screen, `FRAMEBUFFER`, its buttons on a controller |
| MMBasic for Windows | `mmbasic -s MMB4W prog.bas` | `MODE`, `PAGE` |

## What's different here

| What | On a Mac and on Linux |
| --- | --- |
| Screen | There are no screen modes. A program opens a window with `GRAPHICS WINDOW` and [draws into it](docs/graphics.md). `MODE` and `PAGE` need `-s` |
| `PRINT` | Writes to the terminal, even with a window open. `TEXT` writes into the window. With `-s` it writes on the screen of the machine too |
| Editor | `OPTION EDITOR VIM`, `VSCODE` or `NANO` makes `EDIT` open [your own editor](docs/your-own-editor.md). |
| Drives | `A:/`, `B:/` and `C:/` are folders in [MMBasic's directory](docs/your-files.md) |
| File names | Linux tells `Data` from `data`. With `-s` a program finds its file either way |
| Databases | On Linux `SQL` needs the SQLite library, `libsqlite3-0` on Debian and Ubuntu |
| Saving | Your program is a file, and the editor saves straight into it. `SAVE "copy.bas"` writes a copy |
| Hardware | There are no pins and no buses. `SETPIN`, `I2C`, `SPI` and the like stop with `Not supported on this platform`, which `ON ERROR SKIP` [can catch](docs/compatibility.md) |
| `CSUB`, `CFUNCTION` | The program loads, but calling one stops it. The machine code is for another processor |
| Game controllers | `DEVICE GAMEPAD` reads a controller connected to your computer. It [takes the place](docs/controllers.md) of the PicoMite's `GAMEPAD` |
| Which machine | `MM.INFO$(DEVICE)` answers `MMB4M` on a Mac and `MMB4L` on Linux, and with `-s` the machine you chose |
| Box characters | A Colour Maximite 2 program that prints them needs [`OPTION CODEPAGE CMM2`](docs/options.md) |
| Timing | `PAUSE` and `SETTICK` are less exact than on a microcontroller |
| Serial ports | On a Mac they're named `/dev/cu.*` and go up to 230400 baud, on Linux `/dev/ttyUSB0` and the like |
| Memory | 128 MB for variables and 1 MB for the program, and you can [set more](docs/limits.md) for variables |

[Differences](docs/differences.md) has the rest.

## Voices

`PLAY TTS` speaks English with the voice of SAM. For UK and US English, German, French, Spanish and Italian download [mmb4m-voices.zip](https://github.com/TomSchimana/mmb4m/releases/latest/download/mmb4m-voices.zip) and copy its folder `tts` into MMBasic's directory. [Speech](docs/speech.md) shows how.

## Where to find what

| You want to | Read |
| --- | --- |
| Learn MMBasic from the beginning | The [documentation](docs/README.md), with a page for each topic |
| See whole programs with their explanation | [A game](docs/example-snake.md), [a clock](docs/example-clock.md), [a web page](docs/example-web-server.md) and [eleven more](docs/README.md#whole-programs) |
| Look up a command | [All commands](docs/commands.md) and [all functions](docs/functions.md), in full the [PicoMite manual](https://geoffg.net/picomite.html) or the [Colour Maximite 2 manual](https://geoffg.net/maximite.html). [Manuals](docs/manuals.md) lists more |
| Use the terminal, the shell or a controller in a program | [The shell](docs/shell.md), [the terminal](docs/terminal.md), [controllers](docs/controllers.md) |
| Find your settings and MMBasic's files | [Your files](docs/your-files.md) |
| Let a program speak | [Speech](docs/speech.md) |
| Make a program faster | [Faster programs](docs/faster-programs.md) |
| Solve a problem | [Troubleshooting](docs/troubleshooting.md) |
| Build MMB4M yourself | [Building MMB4M](docs/building.md) |
| Ask about MMBasic | [The Back Shed](https://www.thebackshed.com/forum/ViewForum.php?FID=16), the forum where its authors post |
| Report a problem with MMB4M | An [issue](https://github.com/TomSchimana/mmb4m/issues), or [schimana.net](https://schimana.net) |

All pages are in the [documentation](docs/README.md).

## Credit and licence

MMBasic is the work of **Geoff Graham** and **Peter Mather**. [MMBasic for Linux](https://github.com/thwill1000/mmb4l), including its graphics, sound and console, is the work of **Thomas Hugo Williams**, and that interpreter is the one you're running. MMB4M adds what is needed to build and run it on a Mac, and since 0.2 many commands from the PicoMite and the Colour Maximite 2.

My thanks to Thomas Hugo Williams for years of work on MMB4L, and for the permission to build on it. Without that work there would be no Mac version.

MMB4M is not an official release of MMBasic. Geoff Graham gave permission for it, and the name "MMBasic" and the original copyright message stay.

MMBasic has its own modified BSD licence with five conditions, word for word in [LICENSE.MMBasic](licenses/MMB4L/LICENSE.MMBasic). [LICENSE](LICENSE) says who holds what, and `LICENSES.txt` in each download has the licences of everything in it.
