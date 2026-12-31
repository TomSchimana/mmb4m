' A flight through the stars for a Colour Maximite 2: mmbasic -s CMM2 stars.bas
OPTION EXPLICIT
OPTION BASE 0
CONST N = 399
DIM FLOAT x(N), y(N), z(N), px, py
DIM INTEGER i, bright

MODE 1, 8
PAGE WRITE 1
FOR i = 0 TO N : NewStar i : z(i) = RND * 100 + 1 : NEXT
DO
  CLS
  FOR i = 0 TO N
    z(i) = z(i) - 0.8
    IF z(i) < 1 THEN NewStar i
    px = MM.HRES / 2 + x(i) / z(i)
    py = MM.VRES / 2 + y(i) / z(i)
    IF px < 0 OR py < 0 OR px >= MM.HRES OR py >= MM.VRES THEN
      NewStar i
    ELSE
      bright = 255 - z(i) * 2
      CIRCLE px, py, CHOICE(z(i) < 30, 2, 1), 0, 1, , RGB(bright, bright, 255)
    ENDIF
  NEXT
  TEXT MM.HRES / 2, MM.VRES - 20, "Any key ends the flight", "CM", 1, 1, RGB(CYAN), -1
  PAGE COPY 1 TO 0, B
LOOP UNTIL INKEY$ <> ""

SUB NewStar(k)
  x(k) = (RND - 0.5) * 40000
  y(k) = (RND - 0.5) * 30000
  z(k) = 100
END SUB
