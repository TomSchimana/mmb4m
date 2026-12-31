# The network

Fetch pages, talk to servers and other computers, over the connection your computer already has.

![The weather of a town in the terminal, fetched from the web](images/example-weather.webp)

```basic
DIM INTEGER answer(2000)
nl$ = CHR$(13) + CHR$(10)
WEB OPEN TLS CLIENT "wttr.in", 443
WEB TCP CLIENT REQUEST "GET /Berlin?format=3 HTTP/1.0" + nl$ + "Host: wttr.in" + nl$ + nl$, answer()
WEB CLOSE TCP CLIENT
LONGSTRING PRINT answer()
```

There is no `OPTION WIFI` to set and no password in the program.

## How a request works

1. `WEB OPEN TLS CLIENT` connects. `TLS` is the encrypted connection that `https` uses, on port 443. `WEB OPEN TCP CLIENT` with port 80 is the plain one.
2. `WEB TCP CLIENT REQUEST` sends the text and puts the answer into a [long string](strings.md#longer-than-255-characters). The empty line at the end belongs to it, the server waits for it.
3. The answer begins with a few lines about itself. An empty line follows, then the content.

This takes the content out of an answer:

```basic
DIM INTEGER answer(100), body(100)
nl$ = CHR$(13) + CHR$(10)
LONGSTRING APPEND answer(), "HTTP/1.0 200 OK" + nl$ + "Content-Type: text/plain" + nl$ + nl$ + "Sunny, 21 C"
start = LINSTR(answer(), nl$ + nl$) + 4
LONGSTRING MID body(), answer(), start, LLEN(answer()) - start + 1
LONGSTRING PRINT body()
```

```text
Sunny, 21 C
```

For JSON go on with [`JSON$`](csv-and-json.md#read-json). [Today's weather](example-weather.md) is a whole program.

> [!WARNING]
> The certificate of the server is not checked at first. `WEB TLS CA "cacert.pem"` turns that on, with a [list of certificates](https://curl.se/docs/caextract.html) you download once. Do it before you send a password or a key.

## Other ways to talk

| Command | For |
| --- | --- |
| `WEB PING "192.168.1.20"` | asks whether a computer is there |
| `WEB UDP SEND` | short messages between programs, without a connection |
| `WEB MQTT` | a broker, as smart homes have one |
| `WEB NTP` | the time from a time server, for MMBasic only |
| `WEB TFTP PUT`, `GET` | files to and from [a PicoMite or a Maximite](moving-programs.md) |

`MM.INFO$(IP ADDRESS)` is the address of your computer in its network.

To answer requests yourself, make a [web server](web-server.md).

## What is different here

- **WiFi.** `WEB CONNECT` only checks whether there is a network. A name and a password behind it are ignored.
- **Scan.** `WEB SCAN` lists WiFi networks on Linux, with NetworkManager. On a Mac it stops with an error, as macOS keeps the names to itself.
- **Not there.** `OPTION TELNET CONSOLE`, `OPTION TFTP` and `OPTION WIFI` stop with `Not supported on this platform`.
