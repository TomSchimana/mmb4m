# Roadmap

This roadmap brings MMB4M up to date with the current MMBasic developments by Peter Mather, now version 8 of the PicoMite and the Colour Maximite 2. As they move on, the roadmap follows.

It is preliminary and can change as the work goes on.

## 0.1.4: fixes

- [x] Calculations at the edges of the number range give wrong results, and infinity prints as garbage. ([0.1.4](https://github.com/TomSchimana/mmb4m/releases/tag/v0.1.4))
- [x] Repeated matrix calculations run out of memory. ([0.1.4](https://github.com/TomSchimana/mmb4m/releases/tag/v0.1.4))
- [x] A static variable in a subroutine can be shared by mistake with another subroutine. ([0.1.4](https://github.com/TomSchimana/mmb4m/releases/tag/v0.1.4))
- [x] Some built-in system values, such as the font height, read as zero. ([0.1.4](https://github.com/TomSchimana/mmb4m/releases/tag/v0.1.4))
- [x] Opening a tenth file at the same time hangs. ([0.1.4](https://github.com/TomSchimana/mmb4m/releases/tag/v0.1.4))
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
- [ ] The defects the PicoMite has fixed since, and more than 128 MB of memory for a program.

## 0.3: version 8 programs start

A program written for version 8 should run, or say clearly why it cannot, instead of stopping at its first line.

- [ ] The language behaves as in version 8 where it changed, for example how a minus sign and a power go together, and where `PRINT`'s comma moves to.
- [ ] The options a version 8 program sets are accepted, the compiler's among them.
- [ ] Commands for hardware a Mac does not have, such as pins, buses, sensors and the board itself, and programs in the machines' own machine code, are recognised and report that they are not supported here, instead of being unknown.
- [ ] `REDIM PRESERVE`, to resize an array and keep its contents.
- [ ] More information about the running program and its memory, and a time zone.
- [ ] The interpreter as fast as it can be.

## 0.4: mouse, images and controls

Programs can be operated with the mouse.

- [ ] The mouse in the graphics window.
- [ ] Loading images straight into sprites, rotating and resizing images, flood fill and curves, and the Mandelbrot set.
- [ ] Buttons, sliders, lists, text boxes and the other GUI controls.

## 0.5: text screens, turtle graphics and sound

- [ ] Text screens with windows and panels, in the terminal and in the graphics window.
- [ ] Turtle graphics.
- [ ] The BBC Micro's sound commands, and playing samples.
- [ ] Sound effects that loop and change while they play, such as an engine that follows its revs.

## 0.6: 3D graphics and libraries

- [ ] The 3D engine, for programs that draw and move solid objects.
- [ ] Libraries: a program loads its own library of subroutines before it starts, as Peter Mather's recent games do.

## 0.7: tile maps, the raycaster and framebuffer effects

- [ ] Tile maps and the raycaster.
- [ ] Program and memory slots, kept in files.
- [ ] Framebuffer effects: rows and columns shifted each on its own, a picture turned and zoomed, a floor in perspective.

## 0.8: larger language features

- [ ] User-defined types.
- [ ] Starting another program with the variables kept, and saving variables to restore them later.
- [ ] Regular expressions in string searches.
- [ ] Arrays with a single element, and functions that return arrays.
- [ ] Astronomy: where the sun, the moon and the planets are.

## 0.9: threads and databases

- [ ] Subroutines that run as threads alongside the main program.
- [ ] SQL databases.

## 0.10: programs for one machine

Programs written for a particular machine run unchanged.

- [ ] Colour palettes.
- [ ] The Colour Maximite 2's pages, its transparent colour and its framebuffer larger than the screen.
- [ ] Game controllers such as the Nunchuk.

## 0.11: tools and the Mac

- [ ] The editor's newer features, online help and a file manager.
- [ ] Network connections and serial ports, with file transfer over them.
- [ ] Saving the screen as a picture.

## Under consideration

Ideas that are not decided yet.

- [ ] Limits of a chosen PicoMite model, so a program written for it runs into the same limits on the Mac.
- [ ] A compiler, if it makes programs faster than the interpreter at its fastest.

## Not planned

Hardware a Mac does not have cannot do its work here, and machine code written for the machines' processors does not run on a Mac. From 0.3 their commands say so.
