# Update and remove

Get the newest version, or take MMB4M off your computer without leaving anything behind.

## Which version you have

```sh
mmbasic --version
```

The [latest release](https://github.com/TomSchimana/mmb4m/releases/latest) names the newest one, and the [changelog](https://github.com/TomSchimana/mmb4m/blob/main/CHANGELOG.md) says what is new.

## Update

With Homebrew:

```sh
brew upgrade mmbasic
```

Without it, [download it again](install.md) and put the new file in the place of the old one. Your options, your library and your programs stay, because they are not in that file.

## Remove

1. Take the program away. With Homebrew:

   ```sh
   brew uninstall mmbasic
   brew untap TomSchimana/mmbasic
   ```

   Without it, `which mmbasic` shows where the file is. Delete it.

2. MMBasic's folder holds your options, your history, the library and the drives `A`, `B` and `C`. Look into it, and delete it if you need nothing from there:

   ```sh
   ls ~/.config/mmbasic
   ```

Your own programs lie where you saved them, with a `.bak` beside each one you have changed in the editor. MMB4M puts nothing anywhere else.
