' Today's weather for a place, from open-meteo.com
OPTION EXPLICIT
OPTION BASE 0
CONST NL = CHR$(13) + CHR$(10)
DIM INTEGER answer(4000), i, start
DIM place$ = "Berlin", north$ = "52.52", east$ = "13.41"
DIM path$ = "/v1/forecast?latitude=" + north$ + "&longitude=" + east$

CAT path$, "&current=temperature_2m,wind_speed_10m"
CAT path$, "&daily=temperature_2m_max,temperature_2m_min&timezone=auto&forecast_days=4"

ON ERROR SKIP 3
WEB OPEN TLS CLIENT "api.open-meteo.com", 443
WEB TCP CLIENT REQUEST "GET " + path$ + " HTTP/1.0" + NL + "Host: api.open-meteo.com" + NL + NL, answer(), 8000
WEB CLOSE TCP CLIENT
IF LLEN(answer()) = 0 THEN PRINT "No answer. Are you online?" : END 1

start = LINSTR(answer(), NL + NL) + 4    ' what stands before is about the answer itself
LONGSTRING RIGHT answer(), answer(), LLEN(answer()) - start + 1

CONSOLE FOREGROUND BRIGHT YELLOW
PRINT place$ + ", now " + JSON$(answer(), "current.temperature_2m") + " C, wind " + JSON$(answer(), "current.wind_speed_10m") + " km/h"
CONSOLE RESET
FOR i = 0 TO 3
  PRINT Weekday$(JSON$(answer(), "daily.time[" + STR$(i) + "]"));
  PRINT TAB(12); FORMAT$(VAL(JSON$(answer(), "daily.temperature_2m_min[" + STR$(i) + "]")), "%5.1f");
  PRINT " to "; FORMAT$(VAL(JSON$(answer(), "daily.temperature_2m_max[" + STR$(i) + "]")), "%5.1f"); " C"
NEXT

' 2026-12-24 becomes Thursday
FUNCTION Weekday$(d$)
  Weekday$ = DAY$(RIGHT$(d$, 2) + "-" + MID$(d$, 6, 2) + "-" + LEFT$(d$, 4))
END FUNCTION
