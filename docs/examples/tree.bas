' A tree drawn by the turtle. Each branch grows two smaller ones
OPTION EXPLICIT
DIM k$
RANDOMIZE
GRAPHICS WINDOW 0, 640, 480, , , "Tree"
GRAPHICS WRITE 0
DO
  TURTLE RESET                           ' clears the window too
  CLS RGB(22, 28, 52)
  BOX 0, 440, 640, 40, 0, , RGB(20, 60, 40)
  TURTLE PEN UP
  TURTLE MOVE 320, 445
  TURTLE HEADING 0
  Branch 95, 10
  TEXT 320, 462, "Space grows another one, Esc ends", "CM", 1, 1, RGB(WHITE), -1
  DO : k$ = INKEY$ : PAUSE 20 : LOOP UNTIL k$ <> ""
LOOP UNTIL k$ = CHR$(27)

SUB Branch(length, depth)
  LOCAL turn = 18 + RND * 14
  TURTLE PEN WIDTH MAX(1, depth - 2)
  TURTLE PEN COLOUR CHOICE(depth > 3, RGB(150, 100, 60), RGB(70 + RND * 60, 190, 90))
  TURTLE PEN DOWN
  TURTLE FORWARD length
  IF depth > 1 THEN
    TURTLE PUSH
    TURTLE LEFT turn
    Branch length * (0.68 + RND * 0.14), depth - 1
    TURTLE PEN UP : TURTLE POP
    TURTLE PUSH
    TURTLE RIGHT turn
    Branch length * (0.68 + RND * 0.14), depth - 1
    TURTLE PEN UP : TURTLE POP
  ENDIF
END SUB
