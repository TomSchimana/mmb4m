[← Documentation](README.md)

# Running MMB4M

```sh
mmbasic prog.bas a b c    # run and exit, arguments in MM.CMDLINE$
mmbasic -i prog.bas       # run, then stay at the prompt
mmbasic -d ~/basic        # start in that directory
mmbasic -s "Colour Maximite 2" prog.bas
mmbasic -l Debug          # log level: None, Debug, Info, Warning, Error
mmbasic -v                # version and copyright
mmbasic -h                # the options, and topics to read more about
mmbasic -h devices        # the machines for -s
mmbasic --status          # the editor, the folder and the options you have changed
```

`-s` takes one of these devices: `MMB4M`, the default on a Mac, `MMB4L`, the default on Linux, `MMB4W` for MMBasic for Windows, `CMM2` for the Colour Maximite 2, `PicoCalc`, `PicoMiteVGA`, `PicoMiteHDMI`, `PicoMiteVGAUSB` and `GameMite`. `mmbasic -h devices` lists them too. The other topics are `prompt`, `editor`, `run`, `files` and `tips`. What simulating a device brings back is on [Colour Maximite 2 programs](cmm2.md) and [PicoMite programs](picomite.md).

Nothing is logged unless you ask. `-l Info` or `-l Debug` writes `mmb4l.log` into MMBasic's directory, described below. `MMDIR` in your environment does the same as `-d`.

A program with a space in its name goes in quotes, `mmbasic "my game.bas"`. MMBasic for Windows' form `mmbasic prog.bas,text` works too.

Programs open files by bare name, relative to the working directory.

## The first launch on a Mac

macOS marks every download and refuses to run a marked file without an Apple developer certificate. This version has none:

```sh
xattr -dr com.apple.quarantine mmbasic
```

Once per download. `chmod +x` is not needed, the executable bit survives unzipping.

Notarisation would remove the step for everyone. It needs an Apple Developer account and a Developer ID certificate instead of the current ad-hoc signature.

## Putting it on the PATH

`mmbasic` works from any directory once the file sits somewhere your shell looks.

```sh
mkdir -p ~/bin && mv mmbasic ~/bin/
```

`~/bin` is not on the `PATH` by default; `export PATH="$HOME/bin:$PATH"` in `~/.zshrc` puts it there.

If you build it yourself, link instead of copy and a rebuild takes effect at once:

```sh
ln -sfn "$PWD/bin/mmbasic" ~/bin/mmbasic
```

## Your settings

MMBasic keeps its own things in one directory, `~/.config/mmbasic/`, or under `$XDG_CONFIG_HOME` if you set that: `mmbasic.options` holds the options you set and kept, `mmbasic.history` the lines you typed at the prompt, and the nano configuration and an `AUTORUN.BAS` (see [Options](options.md)) live there too if you put them there. `LIBRARY SAVE` keeps the library there as `library.bas`, `VAR SAVE` the variables as `variables`, and the flash slots are `flash1.bas` to `flash3.bas`, with the data of `FLASH DISK LOAD` in `flash1.bin` to `flash3.bin`. The folders `A`, `B` and `C` are the drives `A:/`, `B:/` and `C:/`, where a program written for a device keeps its files. The folder `tts` has the voices of `PLAY TTS`, if you [added them](speech.md). The token for `GIT` is in `git-token`, see [Differences](differences.md). If you have a `~/.mmbasic/`, MMBasic uses that instead. `OPTION RESET ALL` puts every option back; deleting the directory starts you from nothing.

## At the prompt

`QUIT` leaves. Ctrl-C does not: it stops the running program and gives you the prompt back.

Tab completes a filename as far as it can, and rings the bell when it cannot.

`!` runs a shell command, short for `SYSTEM`. `!ls` lists the directory. `!cd foo` is the exception and becomes `CHDIR "foo"`, because every other `SYSTEM` command runs in a forked process where a directory change would be thrown away.

What follows `!` is passed on as it stands. Variables and expressions in it are not evaluated.

An expression typed at the prompt prints its result, as `CALC` does, and a line that starts with an operator goes on from it: `3 * 4`, then `+ 5`. It can start with a variable or a function too, as in `x + 3` or `SIN(x) * 2`. A subroutine of that name is called instead.

## Files

`FM` opens the file manager, as on the PicoMite: two panels to open, run, edit, copy, move, rename and delete files, described in the [FM manual](https://github.com/UKTailwind/PicoMite/blob/main/docs/FM_User_Manual.md). It shows folders, not the drives `A:`, `B:` and `C:`, and has no track lists and no MIDI. Before a file is replaced it asks: Y replaces it, N leaves it, A replaces all the rest, Esc stops.

`ZMODEM SEND file$` and `ZMODEM RECEIVE` move files between MMBasic and a terminal program that speaks ZMODEM, such as Tera Term, and `XMODEM` does the same for one that speaks XMODEM.

## Help

`HELP` and `HELP topic` show the pages of `help.txt`, read from MMBasic's directory, described above, or else from beside the program. The download does not include the file; it is [docs/help.txt](https://github.com/UKTailwind/PicoMite/blob/main/docs/help.txt) of the PicoMite repository.

## Programs that run themselves

A `.bas` file can start with a shebang:

```basic
#!/usr/local/bin/mmbasic
PRINT "Hello"
```

```sh
chmod 755 hello.bas
./hello.bas
```

The path must be absolute and must be where `mmbasic` really is, which `which mmbasic` prints. The line above assumes `/usr/local/bin`. The file needs Unix line endings; with CRLF the shell says `bad interpreter: No such file or directory`.
