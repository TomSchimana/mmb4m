# Questions before you start

Find short answers to what people ask before and after they install MMB4M.

## Does it cost anything?

No. MMBasic has a licence of its own, a BSD licence with conditions about the name and the copyright message. MMB4M keeps them, and the [licence](https://github.com/TomSchimana/mmb4m/blob/main/LICENSE) is part of every download.

## Do I need a PicoMite or a Maximite?

No. MMB4M runs by itself. If you have one, you can write programs on the computer and [copy them over](moving-programs.md).

## Do my programs from the machine run?

Most do. Programs that calculate, print and work with files run as they are. Programs with `MODE`, `PAGE` or `FRAMEBUFFER` need `-s` and the name of the machine. Programs for pins and sensors do not run. [Colour Maximite 2](cmm2.md) and [PicoMite](picomite.md) have the details.

## Is it fast enough for games?

Yes, for the games the machines run. `OPTION COMPILE ON` makes loops and calculations faster, and [faster programs](faster-programs.md) shows what else helps.

## Can I use my own editor?

Yes. `OPTION EDITOR VSCODE` is one of several, see [your own editor](your-own-editor.md). A program is a normal text file.

## Can I give my programs to others?

Yes, as a `.bas` file. Whoever runs it needs `mmbasic` too. MMB4M does not make programs that run without it.

## Does it run on Windows?

No. Peter Mather's [MMBasic for Windows](https://geoffg.net/WindowsMMBasic.html) does.

## Does it send anything out?

No. MMB4M uses the network only when your program does, with `WEB` or `GIT`, or when you type such a command.

## Where do I ask?

About MMBasic at [The Back Shed](https://www.thebackshed.com/forum/ViewForum.php?FID=16), the forum where its authors post. A fault in MMB4M goes into an [issue](https://github.com/TomSchimana/mmb4m/issues).
