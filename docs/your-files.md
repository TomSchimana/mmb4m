# Your files

Where MMBasic keeps your options, your library and the drives of the machines.

`mmbasic --status` names the folder on your computer. It is `~/.config/mmbasic`, unless one of these is true:

- You have a folder `~/.mmbasic`. MMBasic uses that one.
- `XDG_CONFIG_HOME` is set. Then it is `mmbasic` in there.

| In the folder | What it is | Made by |
| --- | --- | --- |
| `mmbasic.options` | your options | `OPTION` |
| `mmbasic.history` | what you typed at the prompt | the prompt |
| `library.bas` | your [library](libraries.md) | `LIBRARY SAVE` |
| `variables` | variables kept for next time | `VAR SAVE` |
| `flash1.bas` to `flash3.bas` | the program slots | `FLASH SAVE` |
| `flash1.bin` to `flash3.bin` | their data | `FLASH DISK LOAD` |
| `A`, `B`, `C` | the drives `A:/`, `B:/` and `C:/` | the first start |
| `AUTORUN.BAS` | the program for [every start](start-by-itself.md) | you |
| `tts` | [voices](speech.md) | you |
| `help.txt` | the text of [`HELP`](running.md#look-something-up) | you |
| `git-token` | the key for [GitHub](git.md) | you |
| `mmb4l.log` | the log | `mmbasic -l Info` |

Everything in it is optional. If you delete a file, MMBasic begins again without it.

## Your programs

They lie where you save them. MMBasic looks for a name without a path in the folder you started it in. `MMDIR` changes that for good:

```sh
export MMDIR="$HOME/basic"
```

With `MMDIR` set, MMBasic looks for programs and files only there, so give a full path for those elsewhere. With this line in `~/.zshrc` or `~/.bashrc` every start begins in that folder, as `mmbasic -d ~/basic` does once.

## Take it to another computer

Copy the folder. `mmbasic.options` and `library.bas` are plain text and work on a Mac and on Linux.
