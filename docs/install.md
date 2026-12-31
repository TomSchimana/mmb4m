# Install MMB4M

Get `mmbasic` onto your Mac or Linux computer with one download, and start it from any folder.

MMB4M runs on **macOS** and on **Linux**, and there is a finished program for both:

| System | Processor | Needs |
| --- | --- | --- |
| [Mac](#on-a-mac) | Apple Silicon | macOS 11 or later |
| [Mac](#on-a-mac) | Intel | macOS 11 or later |
| [Linux](#on-linux) | Intel or AMD, 64 bit | glibc 2.35 or later, as in Ubuntu 22.04 |
| [Linux](#on-linux) | ARM, 64 bit | glibc 2.35 or later, as in Ubuntu 22.04 |

## On a Mac

With [Homebrew](https://brew.sh):

```sh
brew tap TomSchimana/mmbasic
brew install mmbasic
```

Without Homebrew, download the zip for your Mac from the [latest release](https://github.com/TomSchimana/mmb4m/releases/latest):

| Your Mac | File |
| --- | --- |
| Apple Silicon | `mmb4m-<version>-macos-arm64.zip` |
| Intel, with macOS 11 or later | `mmb4m-<version>-macos-x86_64.zip` |

1. Unpack it and open a terminal in that folder.
2. Allow the program. macOS blocks a downloaded program that has no certificate from Apple, and this one has none. You do this once per download:

   ```sh
   xattr -dr com.apple.quarantine mmbasic
   ```

3. Put it where your shell looks for programs:

   ```sh
   mkdir -p ~/bin
   mv mmbasic ~/bin/
   echo 'export PATH="$HOME/bin:$PATH"' >> ~/.zshrc
   ```

4. Open a new terminal.

## On Linux

Download the archive for your processor from the [latest release](https://github.com/TomSchimana/mmb4m/releases/latest):

| Your computer | File |
| --- | --- |
| Intel or AMD, 64 bit | `mmb4m-<version>-linux-x86_64-glibc-2.35.tgz` |
| ARM, 64 bit, such as a Raspberry Pi | `mmb4m-<version>-linux-aarch64-glibc-2.35.tgz` |

Unpack it and put the program where your shell looks for it:

```sh
tar xzf mmb4m-*-linux-*.tgz
mkdir -p ~/.local/bin
mv mmb4m-*-linux-*/mmbasic ~/.local/bin/
```

Most distributions look for programs in `~/.local/bin`. The system needs **glibc 2.35** or newer, as in Ubuntu 22.04, Debian 12 and Raspberry Pi OS 12. `ldd --version` shows yours.

Two things use a library of the system. [`SQL`](databases.md) needs SQLite, `GIT` and `WEB` with `https` need libcurl. Most systems have both. On Debian and Ubuntu this brings them:

```sh
sudo apt install libsqlite3-0 libcurl4
```

## Check it

```sh
mmbasic --status
```

```text
MMBasic for Linux (MMB4M) <version>: status

  System                    Linux x86_64
  Machine                   MMB4L
  Editor                    MMBasic's own
  MMBasic's folder          /home/ada/.config/mmbasic
  Voices of PLAY TTS        SAM. More: mmbasic --help voices

Options you have changed
  None.

  OPTION LIST ALL           Shows all of them at the prompt.
  mmbasic --help tips       Which are worth a look.
```

On a Mac it says `MMBasic for MacOS` and `MMB4M` there.

## If it does not start

| You see | Do this |
| --- | --- |
| macOS refuses to open `mmbasic` | The `xattr` line above, on the file where it is now |
| `command not found` | Open a new terminal, or check that the folder is in `echo $PATH` |
| ``version `GLIBC_2.35' not found`` | The system is older than the download. [Build it yourself](building.md) |
| `cannot execute binary file` | The file is for another processor. `uname -m` shows yours |

The next step is [your first program](first-program.md). [Updates and removal](update-and-uninstall.md) are a page of their own.
