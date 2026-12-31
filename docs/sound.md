# Sound and music

Play tones, music files and instruments while your program goes on.

![The five waves of PLAY SOUND: sine, square, triangle, saw tooth and noise](images/sound.webp)

```basic
FOR i = 1 TO 5
  READ hertz
  PLAY TONE hertz, hertz, 200
  PAUSE 220
NEXT
DATA 392, 440, 349, 175, 262
```

`PLAY TONE left, right, length` plays one tone on each side. The length is in milliseconds. The program does not wait for the end, so `PAUSE` keeps the tones apart.

## Play a file

| Command | For |
| --- | --- |
| `PLAY MP3 "song.mp3"` | music |
| `PLAY WAV "bang.wav"` | short noises |
| `PLAY FLAC "song.flac"` | music without loss |
| `PLAY MODFILE "tune.mod"` | tracker music, which repeats until you stop it, or plays once with a `SUB` behind it |
| `PLAY MIDIFILE "song.mid"` | MIDI, played by the built-in instruments |

A `SUB` named behind the file runs at its end, `PLAY MP3 "song.mp3", Finished`. `PLAY PAUSE`, `PLAY RESUME` and `PLAY STOP` do what they say, and `PLAY VOLUME 50, 50` sets both sides from 0 to 100, for files, tones, instruments and speech. `PLAY SOUND` does not follow it, it has a volume of its own.

`MM.INFO$(SOUND)` tells what is playing, and `OFF` when nothing is.

## Four sounds at once

`PLAY SOUND` has four voices, each with a wave of its own. They sound until you change them:

```basic
PLAY SOUND 1, B, S, 262, 15
PLAY SOUND 2, B, S, 330, 15
PLAY SOUND 3, B, S, 392, 15
PAUSE 1000
PLAY SOUND 1, B, O
PLAY SOUND 2, B, O
PLAY SOUND 3, B, O
```

The values are the voice, the side (`L`, `R` or `B` for both), the wave, the frequency and the volume up to **25**.

| Wave | Sound |
| --- | --- |
| `S` | sine, soft |
| `Q` | square, like an old computer |
| `T` | triangle, like a flute |
| `W` | saw tooth, sharp |
| `N` | noise, for wind and explosions |
| `O` | off |

## An effect for a game

A sound that falls quickly sounds like a shot:

```basic
SUB Laser
  LOCAL f
  FOR f = 1800 TO 200 STEP -80
    PLAY SOUND 4, B, Q, f, 10
    PAUSE 5
  NEXT
  PLAY SOUND 4, B, O
END SUB

Laser
```

## Instruments

After `PLAY MIDI` there are 16 channels with an instrument each, only channel 9 has the drums. Note 60 is the C in the middle of a piano:

```basic
PLAY MIDI
PLAY MIDI CMD &HC0, 19
FOR i = 1 TO 4
  READ note
  PLAY NOTE ON 0, note, 100
  PAUSE 250
  PLAY NOTE OFF 0, note
NEXT
PLAY STOP
DATA 60, 64, 67, 72
```

`&HC0, 19` gives channel 0 a church organ. The numbers are those of General MIDI, counted from 0.

## One kind at a time

Tones, files, MIDI and speech cannot sound together. The second one stops the program with `Sound output in use`. Write `PLAY STOP` before you change from one to another, also after `PLAY SOUND` with `O`. `PLAY EFFECT "bang.wav"` is the exception, it plays over a running MOD file.

## Also there

`PLAY BBC SOUND` and `PLAY BBC ENVELOPE` work as on the BBC Micro. `PLAY ARRAY` and `PLAY SAMPLE` play waves from an array. `PLAY OPL` plays the music of old PC games. `PLAY MODSAMPLE` plays one instrument of a running MOD file, which is how many games make their noises.

`OPTION AUDIO OFF` keeps every program silent. Speech has [a page of its own](speech.md), and [a melody](example-melody.md) is a whole program.
