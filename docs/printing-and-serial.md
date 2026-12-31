# Printers, serial ports and GPS

Print on paper, talk to a board on a cable and read your position.

![PRINT #1 leads to a printer, a board on USB or a GPS receiver, depending on what was opened](images/printing-and-serial.webp)

## Print

`LPT1:` is the printer your computer uses. Write to it as to a file:

```basic
OPEN "LPT1:" FOR OUTPUT AS #1
PRINT #1, "Shopping list"
PRINT #1, "- Milk"
CLOSE #1
```

The page is printed at `CLOSE`, and without it nothing is. Behind the colon stand options for the system's `lp`:

| Write | For |
| --- | --- |
| `"LPT1:-n 2"` | two copies |
| `"LPT1:-d Office"` | another printer |
| `"LPT1:-t 'My list'"` | a title, in single quotes |

`LIST ALL #1` prints your program. If printing fails, `CLOSE` says why and in which file the text still is.

## Serial ports

A board on USB appears as a file. Its name depends on the system:

| System | List them | Such as |
| --- | --- | --- |
| Mac | `!ls /dev/cu.*` | `/dev/cu.usbmodem101` |
| Linux | `!ls /dev/ttyUSB* /dev/ttyACM*` | `/dev/ttyACM0` |

```basic
OPEN "/dev/ttyACM0: 115200" AS #1
PRINT #1, "PRINT 2 + 3"
PAUSE 200
DO WHILE LOC(#1) > 0
  PRINT INPUT$(1, #1);
LOOP
CLOSE #1
```

`LOC(#1)` says how many characters have arrived. This program asks a PicoMite on the cable to calculate.

macOS allows speeds up to **230400**, a higher one fails. On Linux you must be in the group that may use the port, `dialout`, or `uucp` on Arch:

```sh
sudo usermod -aG dialout $USER
```

Log out and in again after that.

## GPS

A receiver on USB is a serial port that MMBasic understands:

```basic
OPEN "/dev/ttyACM0: 9600" AS GPS
DO WHILE NOT GPS(VALID)
  PAUSE 100
LOOP
PRINT GPS(LATITUDE), GPS(LONGITUDE), GPS(TIME)
```

The first position can take minutes, with a clear view of the sky. Time and date are in the time zone of your computer. `STAR` tells where a planet or a star stands, seen from there.
