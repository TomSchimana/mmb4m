# Buttons and controls

Give a window buttons, sliders, lists and gauges, and use them with the mouse or a finger.

```basic
GRAPHICS WINDOW 0, 640, 400, , , "Controls"
GRAPHICS WRITE 0
FONT 4
COLOUR RGB(WHITE), RGB(30, 34, 50)
CLS
DIM c$(2) LENGTH 10 = ("Red", "Green", "Blue")
GUI BUTTON #1, "Play", 20, 20, 120, 44, RGB(WHITE), RGB(BLUE)
GUI SWITCH #2, "ON|OFF", 170, 20, 140, 44, RGB(WHITE), RGB(0, 120, 60)
GUI CHECKBOX #3, "Sound", 340, 26, 30, RGB(YELLOW)
GUI SLIDER #4, 20, 100, 290, 30, RGB(CYAN), RGB(BLACK), 0, 100
GUI LISTBOX #5, c$(), 340, 95, 200, 36, RGB(WHITE), RGB(60, 60, 90)
GUI TEXTBOX #6, 20, 160, 290, 40, RGB(WHITE), RGB(BLACK)
GUI NUMBERBOX #7, 340, 160, 200, 40, RGB(WHITE), RGB(BLACK)
GUI GAUGE #8, 130, 300, 80, RGB(GREEN), RGB(30, 34, 50), 0, 100, 0, "km/h", RGB(GREEN), 60, RGB(YELLOW), 80, RGB(RED)
GUI LED #9, "Ready", 350, 250, 14, RGB(RED)
CTRLVAL(#3) = 1 : CTRLVAL(#4) = 40 : CTRLVAL(#6) = "Ada"
CTRLVAL(#7) = 42 : CTRLVAL(#8) = 72 : CTRLVAL(#9) = 1
```

![A button, a switch, a checkbox, a slider, a list, a text box, a number box, a round gauge and a red light in one window](images/window-controls.webp)

Each control has a number. `CTRLVAL(#4)` reads its value, and `CTRLVAL(#4) = 50` sets it.

## React to a click

`GUI INTERRUPT` names the `SUB` that runs when something is pressed. `CLICK(REF)` is the number of the control:

```basic
GRAPHICS WINDOW 0, 320, 160, , , "Tones"
GRAPHICS WRITE 0
FONT 4
GUI BUTTON #1, "Tone", 20, 50, 130, 50, RGB(WHITE), RGB(BLUE)
GUI BUTTON #2, "End", 170, 50, 130, 50, RGB(WHITE), RGB(RED)
GUI INTERRUPT Pressed
DO : PAUSE 10 : LOOP UNTIL done OR INKEY$ <> ""

SUB Pressed
  SELECT CASE CLICK(REF)
    CASE 1 : PLAY TONE 440, 440, 200
    CASE 2 : done = 1
  END SELECT
END SUB
```

The value of a slider or a list is best read in the main loop, `v = CTRLVAL(#4)`, because it changes while the mouse moves.

## Ask a question

`MSGBOX` draws a box over the window and waits. It gives back the number of the button:

```text
answer = MSGBOX("Save the game?", "Yes", "No")
IF answer = 1 THEN SaveGame
```

A `~` in the text begins a new line.

## The controls

| Control | Its value |
| --- | --- |
| `GUI BUTTON` | 1 while it is held |
| `GUI SWITCH`, `CHECKBOX`, `RADIO` | 1 or 0, it stays |
| `GUI SLIDER`, `SPINBOX` | a number |
| `GUI LISTBOX` | the place in the array, counted from 0 |
| `GUI TEXTBOX`, `NUMBERBOX` | what was entered on the keypad that opens, with the mouse or a finger |
| `GUI GAUGE`, `BARGAUGE`, `LED` | what your program shows with it |
| `GUI FRAME`, `CAPTION`, `DISPLAYBOX` | a border, a text, a text that changes |

`GUI HIDE #1` and `GUI SHOW #1` take one away and bring it back, `GUI DISABLE #1` makes it darker and it no longer reacts, `GUI DELETE ALL` removes all. A `~` in a caption begins a new line there too.
