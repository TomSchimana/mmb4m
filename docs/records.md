# Records of your own

Keep what belongs together under one name, such as the name, place and score of a player.

![A table of four planets with size and moons, printed from records](images/records.webp)

```basic
TYPE Player
  name AS STRING LENGTH 20
  x AS FLOAT
  y AS FLOAT
  score AS INTEGER
END TYPE

DIM hero AS Player
hero.name = "Ada"
hero.x = 100
INC hero.score, 50
PRINT hero.name; " at"; hero.x; " with"; hero.score
```

```text
Ada at 100 with 50
```

`TYPE` describes the record, `DIM … AS` makes one. A `LENGTH` keeps a text field small, which matters when you have thousands.

## Many of them

```basic
TYPE Star
  x AS INTEGER
  y AS INTEGER
END TYPE
DIM sky(99) AS Star
FOR i = 0 TO 99
  sky(i).x = i * 6
  sky(i).y = i * 4
NEXT
PRINT sky(99).x, sky(99).y
```

```text
 594	 396
```

## Hand one to a sub

```basic
TYPE Ball
  x AS FLOAT
  speed AS FLOAT
END TYPE
DIM b AS Ball
b.speed = 2.5
Move b
Move b
PRINT b.x

SUB Move(it AS Ball)
  INC it.x, it.speed
END SUB
```

```text
 5
```

The `SUB` works on your record itself, so the change stays.

## Copy and save

`STRUCT COPY a TO b` copies a whole record. `STRUCT SAVE #1, hero` writes one into an open file and `STRUCT LOAD #1, hero` reads it back:

```basic
TYPE Player
  name AS STRING LENGTH 20
  score AS INTEGER
END TYPE
DIM hero AS Player, again AS Player
hero.name = "Ada" : hero.score = 50
OPEN "hero.dat" FOR OUTPUT AS #1
STRUCT SAVE #1, hero
CLOSE #1
OPEN "hero.dat" FOR INPUT AS #1
STRUCT LOAD #1, again
CLOSE #1
PRINT again.name, again.score
```

```text
Ada	 50
```

Such a file fits only the `TYPE` that wrote it. For data other programs shall read, use [CSV or JSON](csv-and-json.md). A record also goes straight into a [database](databases.md).
