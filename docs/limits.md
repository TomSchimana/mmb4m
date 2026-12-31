# Limits

See how large a program, a variable and a file can get, and how to raise the limit.

| | Limit |
| --- | --- |
| variables, arrays and strings together | 128 MB |
| program code | 1 MB |
| one dimension of an array | 2147483646 |
| variables | 2048 |
| subroutines, functions and labels | 2048 |
| nested `FOR` loops, nested `DO` loops | 128 each |
| calls of a `SUB` or `FUNCTION` inside each other | 1000 |
| threads beside the main program | 16 |
| slots of `FLASH`, of `RAM` | 3, 5 |
| open files | 128 |
| entries `FILES` lists | 2048 |
| width and height of a window or buffer | 8 to 2048 |
| `#DEFINE` entries | 256 |
| windows, buffers and sprites together | 256 |
| controllers | 4 |
| length of a string, and of a path | 255 characters |

A [long string](strings.md#longer-than-255-characters) holds more than 255 characters.

## More memory

128 MB is room for 16 million numbers. `MMB4L_HEAP_SIZE` gives more, counted in KB and up to 2047 MB:

```sh
MMB4L_HEAP_SIZE=524288 mmbasic big.bas
```

That starts with 512 MB. `PRINT MM.INFO(HEAP)` shows how much is free, `MEMORY` at the prompt all of it.
