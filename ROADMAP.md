# Roadmap

This roadmap brings MMB4M up to date with the current MMBasic developments by Peter Mather, now version 8 of the PicoMite and the Colour Maximite 2. As they move on, the roadmap follows.

The order follows one aim: programs written for the PicoMite and the Colour Maximite 2 should run here as far as their language goes. What makes the language the same comes first. The closer something is to one machine's hardware, or the more it is a nice extra, the later it comes.

It is preliminary and can change as the work goes on.

## 0.1.4: fixes

- [x] Calculations at the edges of the number range give wrong results, and infinity prints as garbage. ([0.1.4](https://github.com/TomSchimana/mmb4m/releases/tag/v0.1.4))
- [x] Repeated matrix calculations run out of memory. ([0.1.4](https://github.com/TomSchimana/mmb4m/releases/tag/v0.1.4))
- [x] A static variable in a subroutine can be shared by mistake with another subroutine. ([0.1.4](https://github.com/TomSchimana/mmb4m/releases/tag/v0.1.4))
- [x] Some built-in system values, such as the font height, read as zero. ([0.1.4](https://github.com/TomSchimana/mmb4m/releases/tag/v0.1.4))
- [x] A program with ten files open hangs when it ends. ([0.1.4](https://github.com/TomSchimana/mmb4m/releases/tag/v0.1.4))
- [x] A program close to the memory limit can crash instead of reporting that it is too long. ([0.1.4](https://github.com/TomSchimana/mmb4m/releases/tag/v0.1.4))

## 0.2: more PicoMite commands, higher limits

Programs written for a current PicoMite use language features MMB4M does not have yet. This release adds many of them.

- [x] `BIT()` and `BYTE()`, to read and set single bits of a number and single bytes of a string. ([0.2.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.2.0))
- [x] Arrays with more than 32767 elements per dimension, and more memory for them. ([0.2.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.2.0))
- [x] More variables, deeper nesting of loops, more open files at once. ([0.2.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.2.0))
- [x] Loops that test their condition at the start, trimming strings, the line number of the last error. ([0.2.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.2.0))
- [x] Working on whole arrays in one statement. ([0.2.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.2.0))
- [x] Encryption and base64. ([0.2.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.2.0))
- [x] Saving and loading data, and more information about the running program. ([0.2.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.2.0))

## 0.2.1 to 0.2.3: fixes

- [x] Defects the PicoMite, the Colour Maximite 2 or MMBasic for Windows no longer have, and defects only a Mac shows. ([0.2.1](https://github.com/TomSchimana/mmb4m/releases/tag/v0.2.1))
- [x] More of those defects, among them five that ended the program. ([0.2.2](https://github.com/TomSchimana/mmb4m/releases/tag/v0.2.2))
- [x] The defects the PicoMite has fixed since, and more than 128 MB of memory for a program. ([0.2.3](https://github.com/TomSchimana/mmb4m/releases/tag/v0.2.3))

## 0.3: version 8 programs start

A program written for version 8 should run, or say clearly why it cannot, instead of stopping at its first line.

- [x] The language behaves as in version 8 where it changed, for example how a minus sign and a power go together, and where a block comment may stand. ([0.3.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.3.0))
- [x] Many of the options a version 8 program sets are accepted, the compiler's among them. ([0.3.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.3.0))
- [x] Commands for hardware a Mac does not have, such as pins, buses, sensors and the board itself, and programs in the machines' own machine code, are recognised and report that they are not supported here, instead of being unknown. ([0.3.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.3.0))
- [x] `REDIM PRESERVE`, to resize an array and keep its contents. ([0.3.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.3.0))
- [x] More information about the running program and its memory, and a time zone. ([0.3.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.3.0))
- [x] A program that starts by itself when MMBasic starts, a clock a program can set, and one directory for MMBasic's own files. ([0.3.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.3.0))
- [x] A faster interpreter. ([0.3.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.3.0))
- [x] The commands, functions and options of version 8 still to come stop with `Unimplemented`, which a program can catch, instead of being unknown. ([0.3.1](https://github.com/TomSchimana/mmb4m/releases/tag/v0.3.1))

## 0.4: the language, part one

Language features both machines have and a program may use anywhere.

- [x] User-defined types and structures. ([0.5.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.5.0))
- [x] Arrays with a single element, and functions that return arrays. ([0.5.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.5.0))
- [x] Regular expressions in string searches. ([0.5.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.5.0))
- [x] Starting another program with the variables kept, and saving variables to restore them later. ([0.5.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.5.0))
- [x] `ON ERROR RESTART`. ([0.5.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.5.0))
- [x] Libraries: a program loads its own library of subroutines before it starts, as Peter Mather's recent games do. ([0.5.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.5.0))
- [x] Copying and deleting several files at once. ([0.5.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.5.0))

## 0.5: the language, part two: threads, databases, program slots

- [x] Subroutines that run as threads alongside the main program. ([0.5.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.5.0))
- [x] SQL databases. ([0.5.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.5.0))
- [x] Program and memory slots, kept in files. ([0.5.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.5.0))

## 0.6: images and drawing

- [x] Loading images straight into sprites, rotating and resizing images, the remaining sprite and blit commands. ([0.6.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.6.0))
- [x] Flood fill, curves, and drawing that combines with what is on the screen. ([0.6.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.6.0))
- [x] Loading fonts and GIF images. ([0.6.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.6.0))

## 0.7: screens, graphics and tools

- [x] Text screens with windows and panels, in the terminal and in the graphics window. ([0.7.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.7.0))
- [x] Turtle graphics. ([0.7.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.7.0))
- [x] The 3D engine, for programs that draw and move solid objects. ([0.7.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.7.0))
- [x] Tile maps and the raycaster. ([0.7.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.7.0))
- [x] Framebuffer effects: rows and columns shifted each on its own, a picture turned and zoomed, a floor in perspective. ([0.7.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.7.0))
- [x] Colour palettes, and the Colour Maximite 2's pages, its transparent colour and its framebuffer larger than the screen. ([0.7.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.7.0))
- [x] The editor's newer features, online help and a file manager. ([0.7.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.7.0))
- [x] File transfer over the terminal and the serial ports. ([0.7.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.7.0))
- [x] Saving the screen as a PNG file, also with a key. ([0.7.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.7.0))
- [x] Astronomy: where the sun, the moon and the planets are, and the Mandelbrot set. ([0.7.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.7.0))

## 0.9: sound, mouse and controllers

- [x] Playing samples, and sound effects that loop and change while they play, such as an engine that follows its revs. ([0.9.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.0))
- [x] Music: MIDI files and notes, played by a synthesizer in software, as on the Colour Maximite 2. ([0.9.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.0))
- [x] The BBC Micro's sound commands. ([0.9.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.0))
- [x] The mouse in the graphics window, with buttons, sliders, lists, text boxes and the other GUI controls. ([0.9.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.0))
- [x] Game controllers read as a Nunchuk. ([0.9.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.0))
- [x] The commands, functions and options of version 8 that still answered `Unimplemented`, speech aside. ([0.9.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.0))
- [x] Neural networks trained on a PC (`NN`), and a folder kept in step with GitHub (`GIT`). ([0.9.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.0))
- [x] A compiler: `OPTION COMPILE` makes programs faster. ([0.9.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.0))
- [x] Peter Mather's published programs run here and compared. ([0.9.0](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.0))

## 0.9.1: files and the editor

- [x] A whole program pasted into the editor arrives as it was. ([0.9.1](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.1))
- [x] The drives `A:/`, `B:/` and `C:/` as folders a program can write to. ([0.9.1](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.1))
- [x] A file error a program can go on after, as on the Colour Maximite 2. ([0.9.1](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.1))
- [x] A program can tell a Mac from Linux. ([0.9.1](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.1))
- [x] On Linux, file names in upper or lower case, as on the machines. ([0.9.1](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.1))

## 0.9.2: speech, resolutions, and Linux to download

- [x] Speech: `PLAY TTS` and `PLAY TTS PHONETIC`. ([0.9.2](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.2))
- [x] All of the PicoMite's HDMI resolutions. ([0.9.2](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.2))
- [x] Help with topics: `mmbasic --help`. ([0.9.2](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.2))
- [x] Programs for Linux to download, for Intel and AMD processors and for 64-bit ARM. ([0.9.2](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.2))

## 0.9.3: the network, voices, and help when you start it

- [x] A mistake on the command line is explained, with what is possible. ([0.9.3](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.3))
- [x] `mmbasic --status` shows what is set, and `--help` has more topics. ([0.9.3](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.3))
- [x] The network: the `WEB` commands. ([0.9.3](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.3))
- [x] `PLAY TTS` in six languages. ([0.9.3](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.3))
- [x] A GPS receiver on a serial port, and `STAR`. ([0.9.3](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.3))
- [x] `CPU`, `WATCHDOG` and `RTC`. ([0.9.3](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.3))
- [x] GIF images opened from the file manager. ([0.9.3](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.3))

## 0.9.4: printing

- [x] `OPEN "LPT1:"` prints on the computer's printer. ([0.9.4](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.4))
- [x] Lists of variables, commands, functions and structures, and `MEMORY`, written to a file or the printer. ([0.9.4](https://github.com/TomSchimana/mmb4m/releases/tag/v0.9.4))

## 1.0: MMBasic version 8

MMB4M 1.0 stands where MMBasic version 8 stands, and comes only when everything has been checked and works. Until then versions stay at 0.9. What version 8 adds in the meantime is added here.

- [ ] Everything above tried out, and what could not be tried named.

## Under consideration

Ideas that are not decided yet.

- [ ] Limits of a chosen PicoMite model, so a program written for it runs into the same limits on the Mac.
- [ ] Joysticks macOS does not recognise as a game controller.
- [ ] Version 8's commands for hardware a Mac has in its own way, such as `CAMERA` and `BLUETOOTH`.

## Not planned

Hardware a Mac does not have cannot do its work here, and machine code written for the machines' processors does not run on a Mac. From 0.3 their commands say so.
