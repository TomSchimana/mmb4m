# Today's weather

Ask a weather service for your town and show today and the next three days in the terminal.

[Open-Meteo](https://open-meteo.com) answers without an account and without a key, for private use. The answer is JSON, and MMBasic reads that with one function.

![Four lines in the terminal: the temperature and the wind now, then the lowest and highest temperature for four days](images/example-weather.webp)

## Try it

1. Save the program below as `weather.bas`.
2. Write your town and its place on earth into the line with `place$`. A map such as [OpenStreetMap](https://www.openstreetmap.org) shows the numbers in its address.
3. Run it with `mmbasic weather.bas`.

## How it works

**The question** is an address with everything the service should tell. `WEB OPEN TLS CLIENT` connects, `WEB TCP CLIENT REQUEST` sends the question and waits up to 8 seconds.

**No network?** `ON ERROR SKIP 3` lets the three lines fail without stopping the program. An empty answer then says it all.

**Away with the head.** An answer begins with lines about itself. The first empty line ends them, and `LINSTR` finds it.

**`JSON$` picks a value** by its way through the answer. A number in brackets counts from 0:

```basic
DIM INTEGER a(100)
LONGSTRING APPEND a(), STR2JSON$("{'daily':{'max':[8.8, 5.9, 4.1]}}")
PRINT JSON$(a(), "daily.max[1]")

FUNCTION STR2JSON$(t$)  ' a quote is easier to write as '
  LOCAL i
  FOR i = 1 TO LEN(t$)
    CAT STR2JSON$, CHOICE(MID$(t$, i, 1) = "'", CHR$(34), MID$(t$, i, 1))
  NEXT
END FUNCTION
```

```text
5.9
```

**The day of the week.** The service writes `2026-12-24`, and `DAY$` wants `24-12-2026`. `Weekday$` turns it round.

## The whole program

```basic title="weather.bas"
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
```

## Make it yours

- **Rain.** Add `,precipitation_sum` behind `temperature_2m_min` and read `daily.precipitation_sum[0]`.
- **A town as an argument.** Take `MM.CMDLINE$` and a small table of places with `SELECT CASE`.
- **Every morning.** Let the computer run it at seven, see [Programs as commands](programs-as-commands.md#run-it-at-fixed-times).
