' A quiz in the terminal: questions, colours and a result
OPTION EXPLICIT
DIM INTEGER i, answer, right, points, count
DIM question$, a$(3)

READ count
CONSOLE CLEAR
FOR i = 1 TO count
  READ question$, a$(1), a$(2), a$(3), right
  Ask
NEXT

PRINT
CONSOLE FOREGROUND BRIGHT YELLOW
PRINT "You have"; points; " of"; count; " points."
CONSOLE RESET
IF points = count THEN PRINT "Everything right!"

SUB Ask
  LOCAL INTEGER n
  CONSOLE FOREGROUND BRIGHT CYAN
  PRINT STR$(i) + ". " + question$
  CONSOLE RESET
  FOR n = 1 TO 3 : PRINT "  "; STR$(n); "  "; a$(n) : NEXT
  DO
    INPUT "Your answer (1 to 3)"; answer
  LOOP UNTIL answer >= 1 AND answer <= 3
  IF answer = right THEN
    INC points
    CONSOLE FOREGROUND BRIGHT GREEN
    PRINT "Right."
  ELSE
    CONSOLE FOREGROUND BRIGHT RED
    PRINT "No, it is " + a$(right) + "."
  ENDIF
  CONSOLE RESET
  PRINT
END SUB

DATA 3
DATA "Which planet is the largest?", "Saturn", "Jupiter", "Earth", 2
DATA "How many bits has a byte?", "8", "10", "16", 1
DATA "What does INKEY$ read?", "a file", "the mouse", "a key", 3
