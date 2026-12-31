# CSV and JSON

Read tables from a spreadsheet and answers from the web, and write tables others can open.

![A bar chart drawn from a table with six months](images/example-chart.webp)

## Read a table

```basic
OPEN "prices.csv" FOR OUTPUT AS #1
PRINT #1, "item,price"
PRINT #1, "Tea,3.50"
PRINT #1, CHR$(34) + "Cake, large" + CHR$(34) + ",12.00"
CLOSE #1

q$ = CHR$(34)
OPEN "prices.csv" FOR INPUT AS #1
LINE INPUT #1, head$
DO WHILE NOT EOF(#1)
  LINE INPUT #1, line$
  item$ = TRIM$(FIELD$(line$, 1, ",", q$), q$, "B")
  price = VAL(FIELD$(line$, 2, ",", q$))
  PRINT item$; TAB(16); FORMAT$(price, "%6.2f")
  INC total, price
LOOP
CLOSE #1
PRINT "Total"; TAB(16); FORMAT$(total, "%6.2f")
```

```text
Tea              3.50
Cake, large     12.00
Total           15.50
```

The fourth value of `FIELD$` names the quote, so a comma between quotes does not split the field. `TRIM$` then takes the quotes off.

A spreadsheet set to German writes `3,50;` with a semicolon between the columns. Then use `";"` as the separator and turn the comma of the price into a point: `MID$(p$, INSTR(p$, ","), 1) = "."`.

## Write one

`PRINT #1, a$; ","; STR$(n)` writes a line. `STR$` keeps the space away that `PRINT` puts in front of a number.

## Read JSON

JSON stands in a long string, because it is nearly always longer than 255 characters. `JSON$` takes one value out by its path:

```basic
DIM INTEGER answer(500)
q$ = CHR$(34)
LONGSTRING APPEND answer(), "{'town':'Ulm','days':[{'max':21.5},{'max':24}]}"
LONGSTRING REPLACE answer(), q$, 2
FOR i = 1 TO LLEN(answer())
  IF LGETSTR$(answer(), i, 1) = "'" THEN LONGSTRING REPLACE answer(), q$, i
NEXT
PRINT JSON$(answer(), "town")
FOR i = 0 TO 1
  PRINT "Day"; i + 1; ": "; JSON$(answer(), "days[" + STR$(i) + "].max")
NEXT
```

```text
Ulm
Day 1: 21.5
Day 2: 24
```

The path names each step, with a point between them and the place in a list in brackets, counted from 0. The loop in the middle only turns `'` into quotes, so the example is readable. An answer from the web needs none of it, as in [the weather example](example-weather.md).

## Load a file as a whole

```basic
OPEN "data.json" FOR OUTPUT AS #1
PRINT #1, "[1, 2, 3]"
CLOSE #1
DIM INTEGER text(1000)
OPEN "data.json" FOR INPUT AS #1
DO WHILE NOT EOF(#1)
  LONGSTRING APPEND text(), INPUT$(200, #1)
LOOP
CLOSE #1
PRINT JSON$(text(), "[2]")
```

```text
3
```

`DIM INTEGER text(1000)` has room for 8000 characters. When data grows or several programs use it, a [database](databases.md) is the better place.
