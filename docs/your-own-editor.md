# Your own editor

Let `EDIT` open VS Code, vim, nano or any other editor you like to work with.

```basic
OPTION EDITOR VSCODE
```

Type it once at the prompt. It is kept, and `OPTION RESET EDITOR` brings back MMBasic's own.

## Editors it knows

| Editor | Type | Needs |
| --- | --- | --- |
| VS Code | `OPTION EDITOR VSCODE` | its `code` command. In VS Code choose "Shell Command: Install 'code' command in PATH" |
| vim | `OPTION EDITOR VIM` | nothing on a Mac |
| nano | `OPTION EDITOR NANO` | GNU nano, see below |
| Sublime Text | `OPTION EDITOR SUBLIME` | its `subl` command |

`ATOM`, `GEANY`, `GEDIT`, `LEAFPAD`, `VI` and `XED` work as well.

## Any other

Give the command as text. `${file}` becomes the file and `${line}` the line for the cursor:

```basic
OPTION EDITOR "nvim +${line} ${file}"
```

An editor with a window of its own may return at once. That does no harm: save there, then type `RUN`.

## Another window instead

You do not need `EDIT` at all. Keep the file open in any editor, save it there, and type `RUN` at the prompt. MMBasic reads the file afresh each time.

## nano with MMBasic's keys

The `nano` of macOS is another program, `pico`, and reads no settings. Install the real one with `brew install nano`.

The folder [resources](https://github.com/TomSchimana/mmb4m/tree/main/resources) on GitHub has a file that gives nano the colours and keys for BASIC. Download `mmbasic.nanorc` and put it into [MMBasic's folder](your-files.md).

| Key | What it does |
| --- | --- |
| `Ctrl-S`, `F2` | saves |
| `Ctrl-Q`, `F1` | leaves |
| `Ctrl-F`, `Ctrl-G` | finds, finds the next |
| `Ctrl-H` | replaces |
| `Ctrl-Space`, `F4` | begins to mark |
| `Ctrl-C`, `Ctrl-X`, `Ctrl-V` | copies, cuts, pastes |
| `Ctrl-Z`, `Ctrl-Y` | takes back, does again |
| `Ctrl-K` | removes the line |
| `Ctrl-J` | goes to a line |

`mmbasic.syntax.nanorc` has the colours alone, for a nano with keys of your own.

## When it does not open

`Editor could not be run` means that the shell does not find the program. `mmbasic --status` shows which one is set. Aliases from `.zshrc` do not count, so write the real command.

With an editor of your own no key runs the program: save, leave it, type `RUN`.
