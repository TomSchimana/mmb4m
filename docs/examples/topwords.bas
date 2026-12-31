#!/usr/bin/env mmbasic
' The most frequent words of a text: topwords.bas letter.txt 5
OPTION EXPLICIT
OPTION BASE 0
CONST MOST = 5000
DIM word$(MOST) LENGTH 30, count(MOST), place%(MOST), c$, w$
DIM text$ = FIELD$(MM.CMDLINE$, 1, " ")
DIM INTEGER n, i, k, limit = VAL(FIELD$(MM.CMDLINE$, 2, " "))

IF text$ = "" THEN PRINT "Use: topwords.bas <file> [how many]" : END 2
IF NOT MM.INFO(EXISTS text$) THEN PRINT "There is no " + text$ : END 1
IF limit = 0 THEN limit = 10

OPEN text$ FOR INPUT AS #1
DO WHILE NOT EOF(#1)
  c$ = LCASE$(INPUT$(1, #1))
  IF INSTR("abcdefghijklmnopqrstuvwxyz'", c$) THEN
    IF LEN(w$) < 30 THEN CAT w$, c$
  ELSE
    CountWord w$
    w$ = ""
  ENDIF
LOOP
CountWord w$
CLOSE #1
IF n = 0 THEN PRINT "No words." : END 1

SORT count(), place%(), 1, 0, n
FOR i = 0 TO MIN(limit, n) - 1
  PRINT STR$(count(i), 5); "  "; word$(place%(i))
NEXT

SUB CountWord(t$)
  IF LEN(t$) < 4 THEN EXIT SUB
  FOR k = 0 TO n - 1
    IF word$(k) = t$ THEN INC count(k) : EXIT SUB
  NEXT
  IF n < MOST THEN word$(n) = t$ : count(n) = 1 : INC n
END SUB
