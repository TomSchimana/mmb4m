[← Documentation](README.md)

# Speech

```basic
PLAY TTS "Hello, I am your computer."
```

Your program goes on while it speaks. `MM.INFO$(SOUND)` is `TTS` until it's done. Wait for that before you send the next text.

## The voice that is always there

SAM, the Software Automatic Mouth from 1982, speaks English. Speed, pitch, mouth and throat change it, and `PLAY TTS PHONETIC` takes phonemes.

```basic
PLAY TTS "And I can sound like this.", 92, 60, 190, 190
```

## Voices in six languages

The Colour Maximite 2 also speaks UK and US English, German, French, Spanish and Italian, with the voices of PicoTTS. MMB4M can too. They're a download of their own, you add them once.

Get [mmb4m-voices.zip](https://github.com/TomSchimana/mmb4m/releases/latest/download/mmb4m-voices.zip) (5 MB), unpack it and copy its folder `tts` into MMBasic's directory:

```sh
mkdir -p ~/.config/mmbasic
cp -R tts ~/.config/mmbasic/
```

`mmbasic --help voices` shows the folder on your computer, and [Running MMB4M](running.md) says more about it. Each voice is two files, so you can leave out the ones you don't want. The same files are in the folder [tts](../tts) of the repository.

```basic
PLAY TTS VOICE "de"
PLAY TTS "Guten Tag, ich spreche Deutsch."
PLAY TTS FILE "story.txt"
PLAY TTS CLOSE
```

`VOICE` picks the voice for what follows, `gb`, `us`, `de`, `fr`, `es` or `it`. With these voices a text you send while another is spoken waits its turn. `FILE` reads a text file out. `CLOSE` stops and gives the memory back. A subroutine named behind the text is called when it has been spoken:

```basic
PLAY TTS "That was all.", finished
```

A number behind the text is SAM's speed, so SAM speaks it. Without any voices SAM speaks everything, and the subroutine comes after his four numbers, `PLAY TTS "That was all.", , , , , finished`.
