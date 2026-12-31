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
