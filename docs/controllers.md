# Game controllers

Read up to four controllers, with buttons, sticks, triggers and rumble.

![A controller with the value of each button, and the two sticks LX, LY and RX, RY](images/controllers.webp)

```basic
DEVICE GAMEPAD OPEN 1
GRAPHICS WINDOW 0, 320, 240
GRAPHICS WRITE 0
x = 160 : y = 120
DO
  b = DEVICE(GAMEPAD 1, B)
  IF b AND 32 THEN INC y, 2
  IF b AND 64 THEN INC x, 2
  IF b AND 128 THEN INC y, -2
  IF b AND 256 THEN INC x, -2
  INC x, DEVICE(GAMEPAD 1, LX) / 10000
  INC y, DEVICE(GAMEPAD 1, LY) / 10000
  CLS
  CIRCLE x, y, 10, 1, 1, RGB(YELLOW), RGB(YELLOW)
  PAUSE 16
LOOP UNTIL (b AND 2) OR INKEY$ <> ""
DEVICE GAMEPAD CLOSE 1
```

Connect the controller by USB or Bluetooth before the program starts. The d-pad and the left stick move the ball, Start ends the program.

## The buttons

`DEVICE(GAMEPAD 1, B)` holds all of them in one number. `AND` picks one out:

| Value | Button | Value | Button |
| --- | --- | --- | --- |
| 1 | R | 256 | left |
| 2 | Start | 512 | ZR |
| 4 | Home | 1024 | X, square |
| 8 | Select | 2048 | A, cross |
| 16 | L | 4096 | Y, triangle |
| 32 | down | 8192 | B, circle |
| 64 | right | 16384 | ZL |
| 128 | up | | |

## Sticks and triggers

`LX`, `LY`, `RX` and `RY` go from **-32768 to 32767**, with 0 in the middle. A stick rarely rests at exactly 0, so ignore values below about 4000. `L` and `R` are the triggers, 0 to 32767.

`H` is the d-pad alone, `T` the type of the controller, and `GX` to `GZ` and `AX` to `AZ` its motion sensors, if it has them.

## A button as an interrupt

`DEVICE GAMEPAD OPEN 1, Pressed` runs the `SUB` `Pressed` at each press of a button.

## Shake it

`DEVICE GAMEPAD RUMBLE 1, 40000, 40000, 300` shakes for 0.3 seconds, with a value for the slow and one for the fast motor. `DEVICE GAMEPAD LED 1, 255, 0, 0` colours the light of controllers that have one.

## When it is not found

| Message | Do this |
| --- | --- |
| `There are 0 joysticks available` | Connect it first, then start the program |
| `Couldn't find mapping for device` | The controller is unknown. The [gamepad tool](https://www.generalarcade.com/gamepadtool/) makes a line for it. Put that into the environment variable `SDL_GAMECONTROLLERCONFIG` before you start `mmbasic` |

`MM.INFO$(GAMEPAD 1)` gives a line with the name of the controller in it, and is empty when there is none.

Programs for a Colour Maximite 2 read a controller as a Wii Classic or Nunchuk, see [there](cmm2.md).
