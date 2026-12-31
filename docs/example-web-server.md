# A dashboard in the browser

Show how your computer is doing on a page that every phone in the house can open.

The program measures once a second. A page shows the time, the load and the free space, and a field takes a note from whoever looks at it.

![A dark page in a browser with the time, the load of the computer, the free space on the disk and a note](images/example-web-server.webp)

## Try it

1. Save the program below as `dashboard.bas` and the page as `dashboard.html`, both in one folder.
2. Start it:

   ```sh
   mmbasic dashboard.bas
   ```

3. Open `http://localhost:8080`. From another device use the address of your computer, which `PRINT MM.INFO$(IP ADDRESS)` shows.
4. `Ctrl-C` ends it.

> [!WARNING]
> Everybody in your network can open the page. Do not make it reachable from the internet.

## How it works

**Two things at once.** The main loop measures. When somebody opens the page, `Visitor` interrupts it, answers and lets it go on.

**The page is a normal file** with variables in curly brackets. `{load$}` becomes the value at that moment. A bracket that should stay one is written twice, `{{`, as in the styles.

**The address decides.** The second word of a request is what was asked for:

```basic
request$ = "GET /note?is=buy+milk HTTP/1.1"
path$ = FIELD$(request$, 2, " ")
PRINT path$
IF LEFT$(path$, 9) = "/note?is=" THEN PRINT "A note: "; MID$(path$, 10)
```

```text
/note?is=buy+milk
A note: buy+milk
```

**Never trust what comes in.** `Clean$` keeps only letters, digits and spaces. A note with HTML in it would otherwise become part of your page.

**Every request gets an answer**, unknown ones the number 404. A browser asks for an icon on its own, and would wait for it.

## The whole program

```basic title="dashboard.bas"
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
```

```html title="dashboard.html"
<!doctype html>
<title>Dashboard</title>
<meta name="viewport" content="width=device-width">
<meta http-equiv="refresh" content="30;url=/">
<style>
  body {{ font: 18px sans-serif; background: #14203a; color: #eef; margin: 2em auto; max-width: 36em; padding: 0 1em; }
  div {{ background: #22315a; border-radius: 12px; padding: 1em; margin: 1em 0; }
  b {{ font-size: 2em; display: block; }
</style>
<h1>{TIME$}</h1>
<div>Load of the computer <b>{load$}</b></div>
<div>Free on the disk <b>{free$} GB</b></div>
<div>Last note <b>{note$}</b>
  <form action="/note"><input name="is"> <input type="submit" value="Send"></form></div>
<p>Pages shown so far: {visits}</p>
```

## Make it yours

- **A switch.** A link to `/lamp` in the page, and a `SYSTEM` command for it in `Visitor`.
- **Your own values.** Anything a program can read can stand in the brackets, also `{TIME$}` or a function of yours.
- **Always on.** Start it with the computer, see [Programs that start by themselves](start-by-itself.md).
