# A web server

Show what your program knows in a browser, on this computer and on every phone in the house.

![A page in the browser with the values of a running program](images/example-web-server.webp)

```basic title="server.bas"
OPTION TCP SERVER PORT 8080
DIM INTEGER request(1000), visits
WEB TCP INTERRUPT Visitor
PRINT "Open http://localhost:8080"
DO
  PAUSE 100
LOOP

SUB Visitor
  LOCAL INTEGER c
  FOR c = 1 TO MM.INFO(MAX CONNECTIONS)
    IF MM.INFO(TCP REQUEST c) THEN
      WEB TCP READ c, request()
      INC visits
      WEB TRANSMIT PAGE c, "index.html"
    ENDIF
  NEXT
END SUB
```

Put this beside it as `index.html`:

```html
<h1>Visitor {visits}</h1>
<p>It is {TIME$}.</p>
```

Run the program and open `http://localhost:8080`. `Ctrl-C` ends it.

## How it works

- `OPTION TCP SERVER PORT` opens the server. Ports below 1024 are for the administrator on Linux.
- `WEB TCP INTERRUPT` names the `SUB` for visitors. It runs when a request has arrived.
- `MM.INFO(TCP REQUEST c)` says whether connection `c` is waiting. Several visitors can come at once, so the loop looks at all of them.
- `WEB TRANSMIT PAGE` sends the file. What stands in `{ }` is worked out first, a variable or any other expression. In styles and scripts write the opening bracket twice, `{{`, and it stays one.

## Answer different addresses

The request is a text that begins with `GET /temperature HTTP/1.1`. The second word is the address:

```basic
DIM INTEGER request(100)
LONGSTRING APPEND request(), "GET /lamp?on=1 HTTP/1.1"
path$ = FIELD$(LGETSTR$(request(), 1, 200), 2, " ")
PRINT path$
IF LEFT$(path$, 5) = "/lamp" THEN PRINT "Lamp "; RIGHT$(path$, 1)
```

```text
/lamp?on=1
Lamp 1
```

| Send with | What goes out |
| --- | --- |
| `WEB TRANSMIT PAGE c, "a.html"` | a page with your variables in it |
| `WEB TRANSMIT FILE c, "a.png", "image/png"` | a file as it is, with its type |
| `WEB TRANSMIT CODE c, 404` | only a number, here "not found" |

Answer **every** request, also one you do not know. A visitor without an answer waits.

## Who can reach it

Every computer in your network, at the address `PRINT MM.INFO$(IP ADDRESS)` shows, with `:8080` behind it. macOS may ask whether `mmbasic` may accept connections.

> [!WARNING]
> There is no password and no encryption. Use it in your own network, end the program when you are done, and do not open it to the internet.

[A dashboard in the browser](example-web-server.md) builds a larger one.
