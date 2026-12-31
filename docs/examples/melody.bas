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
