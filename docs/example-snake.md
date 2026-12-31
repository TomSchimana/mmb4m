# Snake

Write a whole game with keys, sound, points and a record that is kept.

The snake runs on its own. You steer it with the arrow keys to the red food. Each bite makes it longer and faster, and the edge or its own body ends the game.

![A long green snake winds through a dark field towards a red dot. Below it stand the points and the record](images/example-snake.webp)

## Try it

1. Save the program below as `snake.bas`.
2. Start it with `mmbasic snake.bas`.
3. Steer with the **arrow keys**. **Space** plays again, **Esc** ends the game.

## How it works

**A snake is two arrays.** `x()` and `y()` hold its parts. `head` and `tail` say where in the arrays it begins and ends. To move, the head goes one place on and the tail follows. Nothing is copied, and only two squares are drawn, so a long snake is as fast as a short one.

At the end of the array it goes on at the start. `MOD` does that:

```basic
place = 703
place = (place + 1) MOD 704
PRINT place
```

```text
 0
```

**The keys** are read before each step until one of them makes a turn. The next one waits for the next step. So a snake that moves right can never turn straight to the left, however quick you are.

**The food** may not lie on the snake. `NewFood` tries places until one is free.

**The record** is a variable that stays. `VAR RESTORE` brings `best%` back at the start, `VAR SAVE` writes it when it was beaten.

**Faster.** `wait` is the pause between two steps. It shrinks by 4 with each bite, down to 50.

## The whole program

```basic title="snake.bas"
' Snake: arrow keys steer, food makes you longer, Esc ends the game
OPTION EXPLICIT
OPTION BASE 0
CONST W = 32, H = 22, CELL = 20, LAST = W * H - 1
DIM INTEGER x(LAST), y(LAST), head, tail, dx, dy, nx, ny
DIM INTEGER foodx, foody, best%, points, over, wait
DIM k$

RANDOMIZE
VAR RESTORE
GRAPHICS WINDOW 0, W * CELL, H * CELL + 30, , , "Snake"
GRAPHICS WRITE 0
DO
  NewGame
  DO
    Steer
    Forward
    PAUSE wait
  LOOP UNTIL over
  Finish
LOOP UNTIL k$ = CHR$(27)

SUB NewGame
  CLS RGB(20, 28, 24)
  head = 3 : tail = 0 : points = 0 : over = 0 : wait = 130 : dx = 1 : dy = 0
  LOCAL INTEGER i
  FOR i = 0 TO 3 : x(i) = 6 + i : y(i) = 10 : Block x(i), y(i), RGB(GREEN) : NEXT
  NewFood
  ShowPoints
END SUB

' one turn for each step, and never the way straight back
SUB Steer
  LOCAL INTEGER ox = dx, oy = dy
  DO
    k$ = INKEY$
    IF k$ = "" THEN EXIT DO
    SELECT CASE ASC(k$)
      CASE 128 : IF dy = 0 THEN dx = 0 : dy = -1
      CASE 129 : IF dy = 0 THEN dx = 0 : dy = 1
      CASE 130 : IF dx = 0 THEN dx = -1 : dy = 0
      CASE 131 : IF dx = 0 THEN dx = 1 : dy = 0
      CASE 27  : over = 1 : EXIT SUB
    END SELECT
  LOOP UNTIL dx <> ox OR dy <> oy
END SUB

SUB Forward
  nx = x(head) + dx : ny = y(head) + dy
  IF nx < 0 OR ny < 0 OR nx >= W OR ny >= H THEN over = 1 : EXIT SUB
  IF nx = foodx AND ny = foody THEN
    INC points
    wait = MAX(50, wait - 4)
    PLAY TONE 880, 880, 40
    NewFood
    ShowPoints
  ELSE
    Block x(tail), y(tail), RGB(20, 28, 24)
    tail = (tail + 1) MOD (LAST + 1)
  ENDIF
  IF OnSnake(nx, ny) THEN over = 1 : EXIT SUB
  head = (head + 1) MOD (LAST + 1)
  x(head) = nx : y(head) = ny
  Block nx, ny, RGB(GREEN)
END SUB

FUNCTION OnSnake(cx, cy) AS INTEGER
  LOCAL INTEGER i = tail
  DO
    IF x(i) = cx AND y(i) = cy THEN OnSnake = 1 : EXIT FUNCTION
    IF i = head THEN EXIT FUNCTION
    i = (i + 1) MOD (LAST + 1)
  LOOP
END FUNCTION

SUB NewFood
  DO
    foodx = INT(RND * W) : foody = INT(RND * H)
  LOOP WHILE OnSnake(foodx, foody) OR (foodx = nx AND foody = ny)
  CIRCLE foodx * CELL + CELL / 2, foody * CELL + CELL / 2, CELL / 2 - 3, 1, 1, RGB(RED), RGB(RED)
END SUB

SUB Block(cx, cy, colour)
  BOX cx * CELL + 1, cy * CELL + 1, CELL - 2, CELL - 2, 1, colour, colour
END SUB

SUB ShowPoints
  BOX 0, H * CELL, W * CELL, 30, 0, , RGB(40, 56, 48)
  TEXT 10, H * CELL + 15, "Points " + STR$(points), "LM", 4, 1, RGB(WHITE), -1
  TEXT W * CELL - 10, H * CELL + 15, "Best " + STR$(best%), "RM", 4, 1, RGB(WHITE), -1
END SUB

SUB Finish
  IF points > best% THEN best% = points : VAR SAVE best% : ShowPoints
  IF k$ = CHR$(27) THEN EXIT SUB
  PLAY TONE 120, 120, 300
  TEXT W * CELL / 2, 180, "Game over", "CM", 5, 1, RGB(YELLOW), RGB(20, 28, 24)
  TEXT W * CELL / 2, 220, "Space plays again, Esc ends", "CM", 4, 1, RGB(WHITE), RGB(20, 28, 24)
  DO : k$ = INKEY$ : PAUSE 20 : LOOP UNTIL k$ = " " OR k$ = CHR$(27)
END SUB
```

## Make it yours

- **No walls.** Replace the line that ends the game at the edge with `nx = (nx + W) MOD W : ny = (ny + H) MOD H`.
- **Slower.** Begin with a `wait` of 200.
- **Stones.** Put a few blocks into an array and let `OnSnake` look there too.
