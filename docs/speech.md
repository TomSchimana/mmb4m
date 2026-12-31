# Speech

Let a program talk, in English at once and in six languages with voices you add.

![A program reads a story and shows each line while it speaks](images/example-reading-aloud.webp)

```basic
PLAY TTS "Hello, I am your computer."
DO WHILE MM.INFO$(SOUND) = "TTS"
  PAUSE 10
LOOP
```

The program goes on while it speaks. The loop waits until it has finished.

## The voice that is always there

It is SAM, the Software Automatic Mouth from 1982. It speaks English, and four numbers change it, for speed, pitch, mouth and throat:

```basic
PLAY TTS "And I can sound like this.", 92, 60, 190, 190
```

`PLAY TTS PHONETIC` takes the sounds of a word in place of its letters, for words it says wrong.

A larger first number is slower, a larger second one is deeper. Without them they are 72, 64, 128 and 128.

## Voices in six languages

The voices of PicoTTS, which the Colour Maximite 2 also has, speak UK and US English, German, French, Spanish and Italian. You add them once:

1. Download [mmb4m-voices.zip](https://github.com/TomSchimana/mmb4m/releases/latest/download/mmb4m-voices.zip), **5 MB**, and unpack it.
2. Copy its folder `tts` into MMBasic's folder:

   ```sh
   mkdir -p ~/.config/mmbasic
   cp -R tts ~/.config/mmbasic/
   ```

`mmbasic --help voices` shows where the folder is on your computer. Each voice is two files, so you can leave out the ones you do not want.

```basic
PLAY TTS VOICE "de"
PLAY TTS "Guten Tag, ich spreche Deutsch."
PLAY TTS FILE "story.txt"
```

`VOICE` holds for everything that follows, with `gb`, `us`, `de`, `fr`, `es` or `it`. A speed and a pitch in percent can stand behind it, `PLAY TTS VOICE "gb", 90, 110`. `FILE` reads a text file out.

## One text after the other

With these voices a new text waits until the one before is finished. With SAM you wait yourself, with the loop at the top, or the program stops with `Sound output in use`.

## Do something at the end

A `SUB` named behind the text runs when it has been spoken. With the added voices it follows the text, `PLAY TTS "That was all.", Finished`. With SAM it follows the four numbers, which may be empty:

```basic
PLAY TTS "That was all.", , , , , Finished
DO : PAUSE 10 : LOOP UNTIL over

SUB Finished
  PRINT "Done"
  over = 1
END SUB
```

`PLAY STOP` breaks off, and `PLAY TTS CLOSE` also gives the memory of the voice back.
