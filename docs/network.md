[← Documentation](README.md)

# The network

`WEB` works as on the Colour Maximite 2 and the PicoMite, and the network is the one your computer already has. There is no `OPTION WIFI` and no password in your program. The commands are described in the [manual of the Colour Maximite 2](manuals.md); this page shows how to start and what is different here.

## Fetch something

```basic
DIM answer%(2000), nl$ = CHR$(13) + CHR$(10)
WEB OPEN TLS CLIENT "wttr.in", 443
WEB TCP CLIENT REQUEST "GET /Berlin?format=3 HTTP/1.0" + nl$ + "Host: wttr.in" + nl$ + nl$, answer%()
WEB CLOSE TCP CLIENT
LONGSTRING PRINT answer%()
```

`TLS` is what `https` uses, `TCP` is a connection without encryption. As on the devices the server isn't checked at first. `WEB TLS CA "cacert.pem"` changes that, with a [list of certificates](https://curl.se/docs/caextract.html) you download once.

## A web server of your own

```basic
OPTION TCP SERVER PORT 8080
DIM request%(1000), visits%
WEB TCP INTERRUPT visitor
DO : PAUSE 100 : LOOP

SUB visitor
  LOCAL c%
  FOR c% = 1 TO MM.INFO(MAX CONNECTIONS)
    IF MM.INFO(TCP REQUEST c%) THEN
      WEB TCP READ c%, request%()
      INC visits%
      WEB TRANSMIT PAGE c%, "index.html"
    ENDIF
  NEXT
END SUB
```

Write `<h1>Visitor {visits%}</h1>` into `index.html`, run the program and open `http://localhost:8080`. Other computers in your network use the address `PRINT MM.INFO$(IP ADDRESS)` shows.

The server listens while your program uses it. macOS may ask whether `mmbasic` may accept connections. Everybody in your network can reach the page, so end the program when you are done.

## Files, messages and the time

`WEB TFTP GET` and `WEB TFTP PUT` copy files from and to a TFTP server. A Colour Maximite 2 or a PicoMite with WiFi is one, so this brings a program to it:

```basic
WEB TFTP PUT "192.168.1.50", "game.bas"
```

`WEB MQTT` talks to a broker, as smart homes have one. `WEB UDP` sends short messages between programs, `WEB PING` asks whether another computer is there.

`WEB NTP` sets MMBasic's date and time from a time server. Your computer's clock stays as it is.

## What is different here

- `OPTION TCP SERVER PORT` and `OPTION UDP SERVER PORT` work in a program too and need no restart. On Linux, ports below 1024 are for the administrator.
- `WEB CONNECT` checks whether there is a network and never changes it. A name and a password after it are ignored.
- `WEB SCAN` lists WiFi networks on Linux, with NetworkManager. On a Mac it stops with an error, as macOS keeps the names to itself.
- `OPTION TELNET CONSOLE`, `OPTION TFTP` and `OPTION WIFI` stop with `Not supported on this platform`.
