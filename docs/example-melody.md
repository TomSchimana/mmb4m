# Play a melody

Write a tune as text, let a piano play it, and watch the keys move.

`E4 E4 F4 G4` is easier to write and to read than a list of frequencies. The program turns each word into a note and shows it on a keyboard.

![Two octaves of a piano keyboard. The key of the note that sounds is orange](images/example-melody.webp)

## Try it

1. Save the program below as `melody.bas`.
2. Start it with `mmbasic melody.bas` and turn the sound on.

| Written | Means |
| --- | --- |
| `C4` | the C in the middle of a piano, one beat long |
| `C5` | the C an octave higher |
| `C4-` | half as long |
| `C4.` | one and a half |
| `C4=` | twice as long |

Write the letters large, with one space between the notes.

## How it works

**From a name to a number.** A MIDI note is a number, 60 for C4, and each octave has 12. The letters C to B stand at 0, 2, 4, 5, 7, 9 and 11, so a small table is enough:

```basic
FOR i = 1 TO 3
  READ n$
  PRINT n$; " is"; 12 * (VAL(MID$(n$, 2, 1)) + 1) + VAL(FIELD$("9,11,0,2,4,5,7", ASC(n$) - 64, ","))
NEXT
DATA "C4", "A4", "G5"
```

```text
C4 is 60
A4 is 69
G5 is 79
```

The table begins with A, because `ASC("A")` is 65.

**An instrument.** `PLAY MIDI CMD &HC0, 4` chooses an electric piano for channel 0. `PLAY NOTE ON` presses a key, `PLAY NOTE OFF` lets it go.

**A short gap.** A note sounds for nine tenths of its time. Without the gap two equal notes would melt into one.

**The keyboard** is drawn in two rounds, first the white keys, then the black ones over them.

## The whole program

```basic title="melody.bas"
' Plays a tune that is written as text, and shows the keys
OPTION EXPLICIT
OPTION BASE 0
CONST W = 700, H = 200
DIM tune$ = "E4 E4 F4 G4 G4 F4 E4 D4 C4 C4 D4 E4 E4. D4- D4="
DIM part$, key$
DIM INTEGER i = 1, note, beat, k

GRAPHICS WINDOW 0, W, H, , , "Ode to Joy"
GRAPHICS WRITE 0
PLAY MIDI
PLAY MIDI CMD &HC0, 4                       ' an electric piano
DO
  part$ = FIELD$(tune$, i, " ")
  IF part$ = "" THEN EXIT DO
  note = 12 * (VAL(MID$(part$, 2, 1)) + 1) + VAL(FIELD$("9,11,0,2,4,5,7", ASC(part$) - 64, ","))
  SELECT CASE MID$(part$, 3)
    CASE "."  : beat = 600                  ' one and a half
    CASE "-"  : beat = 200                  ' half
    CASE "="  : beat = 800                  ' two
    CASE ELSE : beat = 400
  END SELECT
  Keys note
  PLAY NOTE ON 0, note, 110
  PAUSE beat * 0.9
  PLAY NOTE OFF 0, note
  PAUSE beat * 0.1
  INC i
LOOP
PLAY STOP

' two octaves from C4 on, the note that sounds is orange
SUB Keys(now)
  LOCAL INTEGER n, x
  x = 0
  FOR n = 60 TO 83
    IF INSTR("CDEFGAB", Name$(n)) THEN
      BOX x * 50, 0, 50, H, 1, RGB(BLACK), CHOICE(n = now, RGB(ORANGE), RGB(WHITE))
      INC x
    ENDIF
  NEXT
  x = 0
  FOR n = 60 TO 83
    IF INSTR("CDEFGAB", Name$(n)) THEN
      INC x
    ELSE
      BOX x * 50 - 15, 0, 30, 120, 1, RGB(BLACK), CHOICE(n = now, RGB(ORANGE), RGB(BLACK))
    ENDIF
  NEXT
END SUB

FUNCTION Name$(n)
  Name$ = FIELD$("C,c,D,d,E,F,f,G,g,A,a,B", n MOD 12 + 1, ",")
END FUNCTION
```

## Make it yours

- **Another tune.** Write it into `tune$`. One string holds up to 255 characters.
- **Another instrument.** 0 is a piano, 19 a church organ, 40 a violin, 73 a flute.
- **Play it yourself.** Turn the keys `A` to `K` into notes with `INKEY$`.
