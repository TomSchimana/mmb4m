# Build MMB4M yourself

Make `mmbasic` from its source, for a system older or rarer than the downloads are for.

## On a Mac

```sh
xcode-select --install
brew install cmake
git clone https://github.com/TomSchimana/mmb4m
cd mmb4m
make
```

`make ARCH=intel` makes the program for Intel, also on Apple Silicon. Both need macOS 11 or later. The first time SDL2 is fetched and built, so you need the internet.

## On Linux

| System | Install |
| --- | --- |
| Debian, Ubuntu | `sudo apt install git gcc g++ make libsdl2-dev` |
| Arch | `sudo pacman -S git gcc make sdl2-compat` |
| Fedora | `sudo dnf install git gcc gcc-c++ make SDL2-devel` |

```sh
git clone https://github.com/TomSchimana/mmb4m
cd mmb4m
make
```

## The result

It lies in `bin/mmbasic`. Try it and link it, then the next build counts at once:

```sh
bin/mmbasic --status
mkdir -p ~/bin
ln -sfn "$PWD/bin/mmbasic" ~/bin/mmbasic
```

| Type | For |
| --- | --- |
| `make clean` | removes what was built |
| `make distclean` | SDL2 as well |
| `make V=1` | shows every command in full |
| `make help` | lists the targets |

The last build is the one in `bin`, whichever Mac it is for. Copy the first before you make the second.

## Technically

- **SDL2 comes from its source on a Mac.** Homebrew's `sdl2` is a layer over SDL3 and wants a newer macOS. Built here, everything is in one file.
- **The `CMakeLists.txt` of MMBasic for Linux is not used.** It looks for SDL2 in a place macOS does not have. `cmake` is needed for SDL2 alone.
- **C and C++ are compiled apart**, on a Mac by `clang` and `clang++`. The latter would read `.c` files as C++.
- **The program is signed without a certificate.** Apple Silicon refuses programs with no signature at all.
