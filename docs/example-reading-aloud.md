# Have a text read to you

Let the computer read a file aloud, line by line, while you listen.

The line it is reading stands in the terminal, so you can follow. With the added voices it sounds like a person, without them SAM reads it.

![A short story in the terminal, each line in yellow, and the number of lines read at the end](images/example-reading-aloud.webp)

## Try it

1. Save the program below as `reader.bas`.
2. Give it a text file:

   ```sh
   mmbasic reader.bas letter.txt
   ```

3. **Esc** stops it.

For a voice other than SAM, [add the voices](speech.md#voices-in-six-languages) once.

## How it works

**A voice, if there is one.** `PLAY TTS VOICE "gb"` stops a program with an error when the voice is missing. `ON ERROR SKIP` before it lets the program go on, and SAM speaks.

**Wait for the end.** `PLAY TTS` returns at once. `MM.INFO$(SOUND)` is `TTS` for as long as the line is spoken, so the loop shows the next one at the right moment.

**Stop at any time.** The same loop looks at the keyboard. `PLAY STOP` cuts the sentence off.

**Long lines.** A line may have 255 characters. This breaks longer ones: `fold -s -w 200 letter.txt > short.txt`.

**Empty lines** are left out. The voice makes a pause at the end of each line anyway.

## The whole program

```basic title="reader.bas"
' Reads a text file out loud and shows the line it is at
OPTION EXPLICIT
DIM file$ = CHOICE(MM.CMDLINE$ = "", "story.txt", MM.CMDLINE$)
DIM line$
DIM INTEGER spoken

ON ERROR SKIP
PLAY TTS VOICE "gb"                         ' stays with SAM when there are no voices
ON ERROR CLEAR

OPEN file$ FOR INPUT AS #1
DO WHILE NOT EOF(#1)
  LINE INPUT #1, line$
  IF TRIM$(line$, " ", "B") <> "" THEN
    CONSOLE FOREGROUND BRIGHT YELLOW
    PRINT line$
    CONSOLE RESET
    PLAY TTS line$
    DO WHILE MM.INFO$(SOUND) = "TTS"
      IF INKEY$ = CHR$(27) THEN PLAY STOP : END
      PAUSE 20
    LOOP
    INC spoken
  ENDIF
LOOP
CLOSE #1
PRINT "Read"; spoken; " lines."
```

## Make it yours

- **Another language.** `"de"`, `"fr"`, `"es"`, `"it"` or `"us"` in place of `"gb"`.
- **Slower.** `PLAY TTS VOICE "gb", 80` speaks at 80 percent.
- **Read the weather.** Give the first line of [Today's weather](example-weather.md) to `PLAY TTS`, and wait with the loop from above. The end of the program would cut the voice off.
