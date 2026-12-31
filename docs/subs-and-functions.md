# Subs and functions

Give a piece of program a name, hand values to it and get a result back.

![Six houses in different sizes and colours, all drawn by one SUB](images/subs-and-functions.webp)

```basic
Greet "Ada", 2
PRINT Area(3, 4)

SUB Greet(who$, times)
  LOCAL i
  FOR i = 1 TO times
    PRINT "Hello " + who$
  NEXT
END SUB

FUNCTION Area(w, h)
  Area = w * h
END FUNCTION
```

```text
Hello Ada
Hello Ada
 12
```

A `SUB` does something. A `FUNCTION` gives a value back, which you set under its own name. Both can stand anywhere in the file.

## Keep variables apart

`LOCAL` makes a variable that exists only during the call. Without it the `SUB` changes the variable of the same name in the rest of the program. `STATIC` makes one that keeps its value until the next call:

```basic
PRINT NextNumber(), NextNumber(), NextNumber()

FUNCTION NextNumber()
  STATIC n = 100
  INC n
  NextNumber = n
END FUNCTION
```

```text
 101	 102	 103
```

## Give something back through a value

A variable you hand over is the caller's own, so a change comes back. `BYVAL` protects it:

```basic
a = 1 : b = 1
Change a, b
PRINT a, b

SUB Change(x, BYVAL y)
  x = 99
  y = 99
END SUB
```

```text
 99	 1
```

## Leave values out

A value nobody gave is 0 or an empty text, so a default takes one line:

```basic
Bar 5
Bar 5, "="

SUB Bar(size, sign$)
  IF sign$ = "" THEN sign$ = "*"
  PRINT STRING$(size, sign$)
END SUB
```

```text
*****
=====
```

## Hand over an array

Write it with empty brackets, on both sides. `BOUND` says how long it is:

```basic
DIM t(3) = (18, 21, 19, 24)
PRINT "Warmest"; Highest(t())

FUNCTION Highest(v())
  LOCAL i
  Highest = v(0)
  FOR i = 1 TO BOUND(v())
    Highest = MAX(Highest, v(i))
  NEXT
END FUNCTION
```

```text
Warmest 24
```

## Leave early

`EXIT SUB` and `EXIT FUNCTION` go back at once. Calls can stand **1000** deep inside each other, so a function may call itself.

To use the same subs in several programs, put them into a [library or an include file](libraries.md).
