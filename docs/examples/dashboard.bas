' Shows this computer in a browser: http://localhost:8080
OPTION EXPLICIT
OPTION BASE 0
OPTION TCP SERVER PORT 8080
OPTION WEB MESSAGES OFF
DIM INTEGER request(500), visits
DIM note$ = "Nothing yet", load$, free$

WEB TCP INTERRUPT Visitor
PRINT "Open http://localhost:8080 in your browser. Ctrl-C ends it."
DO
  Measure
  PAUSE 1000
LOOP

SUB Measure
  SYSTEM "LC_ALL=C uptime | sed 's/.*averages*: *//' | cut -d' ' -f1 | tr -d ','", load$
  free$ = STR$(MM.INFO(FREE SPACE) \ 1000000000)
END SUB

SUB Visitor
  LOCAL INTEGER c
  LOCAL path$
  FOR c = 1 TO MM.INFO(MAX CONNECTIONS)
    IF MM.INFO(TCP REQUEST c) THEN
      WEB TCP READ c, request()
      path$ = FIELD$(LGETSTR$(request(), 1, 255), 2, " ")
      IF path$ = "/" THEN
        INC visits
        WEB TRANSMIT PAGE c, "dashboard.html"
      ELSEIF LEFT$(path$, 9) = "/note?is=" THEN
        note$ = Clean$(MID$(path$, 10))
        WEB TRANSMIT PAGE c, "dashboard.html"
      ELSE
        WEB TRANSMIT CODE c, 404
      ENDIF
    ENDIF
  NEXT
END SUB

' a browser sends a space as + and signs as % with two digits. Only letters and digits stay
FUNCTION Clean$(t$)
  LOCAL INTEGER i
  LOCAL c$
  FOR i = 1 TO LEN(t$)
    c$ = MID$(t$, i, 1)
    IF c$ = "%" THEN INC i, 2 : CONTINUE FOR
    IF c$ = "+" THEN c$ = " "
    IF INSTR(" abcdefghijklmnopqrstuvwxyz0123456789", LCASE$(c$)) THEN CAT Clean$, c$
  NEXT
END FUNCTION
