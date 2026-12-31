# Programs to and from a machine

Write on the computer, run on a PicoMite or a Colour Maximite 2, and bring programs back.

![Three ways lead from the computer to the machine: the SD card, WEB TFTP and XMODEM](images/moving-programs.webp)

## With the SD card

The simplest way. A `.bas` file is plain text on both sides, so copy it to the card and `RUN` it there.

## Over WiFi

A PicoMite with WiFi and `OPTION TFTP ON` takes files over the network. From MMB4M you send and fetch them:

```basic
WEB TFTP PUT "192.168.1.50", "game.bas"
WEB TFTP GET "192.168.1.50", "scores.txt"
```

Take the address your machine shows with `PRINT MM.INFO(IP ADDRESS)`.

## Over a cable

Open the port and send with `XMODEM`. Type `XMODEM R "game.bas"` on the machine first, then here:

```basic
OPEN "/dev/ttyACM0: 115200" AS #1
XMODEM SEND "game.bas", #1
CLOSE #1
```

[Serial ports](printing-and-serial.md#serial-ports) says how to find the name.

## Paste it

`AUTOSAVE "game.bas"` at the prompt takes a program that you paste into the terminal. **F1** ends it and saves the file, **F2** also runs it. In the [editor](editor.md) you paste directly.

## Write for both sides

| On the machine | Here |
| --- | --- |
| `MODE`, `PAGE` | start with `-s` and the name of the machine |
| pins, `I2C`, `SPI` | an error, which `ON ERROR SKIP` catches |

A program can ask where it runs and choose:

```basic
SELECT CASE MM.DEVICE$
  CASE "MMB4M", "MMB4L"
    PRINT "On a computer"
  CASE ELSE
    PRINT "On a machine"
END SELECT
```

```text
On a computer
```

What is not the same on the two sides is listed on [Differences](differences.md).
