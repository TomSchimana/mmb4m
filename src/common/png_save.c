/*-*****************************************************************************

MMBasic for Linux (MMB4L)

png_save.c

Copyright 2021-2025 Geoff Graham, Peter Mather and Thomas Hugo Williams.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice,
   this list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

3. Neither the name of the copyright holders nor the names of its contributors
   may be used to endorse or promote products derived from this software
   without specific prior written permission.

4. The name MMBasic be used when referring to the interpreter in any
   documentation and promotional material and the original copyright message
   be displayed  on the console at startup (additional copyright messages may
   be added).

5. All advertising materials mentioning features or use of this software must
   display the following acknowledgement: This product includes software
   developed by Geoff Graham, Peter Mather and Thomas Hugo Williams.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDERS OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

*******************************************************************************/

// SAVE PNG: a surface, or part of it, as an 8-bit RGB PNG (colour type 2), written a row at a time.
// Version 8's PngEncoder.c (Geoff Graham and Peter Mather): each row gets the PNG filter whose output
// has the smallest sum of absolute values; the filtered rows are one zlib stream of a single deflate
// block with the fixed Huffman codes and LZ77 matches.

#include <errno.h>
#include <stdlib.h>

#include "cstring.h"
#include "file_private.h"
#include "mmb4l.h"
#include "path.h"
#include "png_save.h"
#include "streamio.h"
#include "utility.h"

#define PNG_MAX_WIDTH  ((PNG_WINDOW - 1) / 3)  // a row and its filter type byte must fit in the ring

// Deflate's length codes 257-285 and its 30 distance codes: base values and extra bits.
static const unsigned LENGTH_BASE[29] = {
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131,
    163, 195, 227, 258 };
static const unsigned LENGTH_EXTRA[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const unsigned DISTANCE_BASE[30] = {
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049,
    3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const unsigned DISTANCE_EXTRA[30] = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13,
    13 };

#define PNG_WINDOW 32768 // the ring of the zlib stream that matches are found in (a power of two, at most 32 KB)
#define PNG_HASHBITS 12  // the match finder's hash: the last place each of 4096 values of three bytes was seen
#define PNG_IDAT 4096    // compressed bytes per IDAT chunk

static struct
{
    FILE *file;
    int rowbytes;           // 3 x the width: RGB, without the filter type byte
    uint8_t *prev, *cur;    // the row above (zeros above the first) and this row, RGB
    uint8_t *win;           // the zlib stream's last PNG_WINDOW bytes
    uint32_t *head;         // hash -> 1 + where those three bytes were last seen (0 = not seen)
    uint32_t pos;           // the bytes in the zlib stream so far
    uint8_t *out;           // the chunk being filled: 8 bytes for its length and type, then the data
    int outlen;             // the data in it
    uint32_t bits;          // the bits not yet written, the first in bit 0
    int nbits;              // how many
    uint32_t adler1, adler2; // the zlib stream's Adler-32, in its two halves
} png;

static void PngPut32(uint8_t *p, uint32_t v)
{
    p[0] = v >> 24;
    p[1] = v >> 16;
    p[2] = v >> 8;
    p[3] = v;
}

// The CRC-32 of a chunk, the standard one.
static uint32_t PngCrc(const uint8_t *p, int n)
{
    uint32_t crc = 0xffffffff;
    while (n--)
    {
        crc ^= *p++;
        for (int i = 0; i < 8; i++)
            crc = crc >> 1 ^ (0xEDB88320 & (0 - (crc & 1)));
    }
    return crc ^ 0xffffffff;
}

// write a chunk whose len bytes of data are at p + 8: its length, type and data, then the CRC of the type and data
static void PngChunk(uint8_t *p, const char *type, int len)
{
    uint8_t crc[4];
    PngPut32(p, len);
    memcpy(p + 4, type, 4);
    PngPut32(crc, PngCrc(p + 4, len + 4));
    fwrite(p, 1, len + 8, png.file);
    fwrite(crc, 1, 4, png.file);
}

static void PngByte(uint8_t b)
{
    png.out[8 + png.outlen++] = b;
    if (png.outlen == PNG_IDAT)
    {
        PngChunk(png.out, "IDAT", PNG_IDAT);
        png.outlen = 0;
    }
}

// n bits of v, the lowest first (deflate's order for everything but the Huffman codes)
static void PngBits(uint32_t v, int n)
{
    png.bits |= v << png.nbits;
    png.nbits += n;
    while (png.nbits >= 8)
    {
        PngByte(png.bits);
        png.bits >>= 8;
        png.nbits -= 8;
    }
}

// an n-bit Huffman code, its top bit first
static void PngCode(uint32_t code, int n)
{
    uint32_t r = 0;
    for (int i = 0; i < n; i++, code >>= 1)
        r = (r << 1) | (code & 1);
    PngBits(r, n);
}

// a byte (0-255), the end of the block (256) or a length (257-285), in deflate's fixed codes
static void PngSymbol(int s)
{
    if (s < 144)
        PngCode(0x30 + s, 8);
    else if (s < 256)
        PngCode(0x190 + s - 144, 9);
    else if (s < 280)
        PngCode(s - 256, 7);
    else
        PngCode(0xC0 + s - 280, 8);
}

// a copy of len bytes (3-258) from dist bytes back (1-32768)
static void PngMatch(unsigned len, unsigned dist)
{
    int i = 28;
    while (LENGTH_BASE[i] > len)
        i--;
    PngSymbol(257 + i);
    PngBits(len - LENGTH_BASE[i], LENGTH_EXTRA[i]);
    i = 29;
    while (DISTANCE_BASE[i] > dist)
        i--;
    PngCode(i, 5); // the fixed distance codes are the code numbers in 5 bits
    PngBits(dist - DISTANCE_BASE[i], DISTANCE_EXTRA[i]);
}

// compress the zlib stream from png.pos to end, which is in the ring
static void PngDeflate(uint32_t end)
{
    const uint32_t m = PNG_WINDOW - 1;
    uint8_t *w = png.win;
    uint32_t p = png.pos;
    while (p < end)
    {
        unsigned len = 0, dist = 0;
        if (end - p >= 3)
        {
            uint32_t h = ((w[p & m] | w[(p + 1) & m] << 8 | w[(p + 2) & m] << 16) * 2654435761u) >> (32 - PNG_HASHBITS);
            uint32_t c = png.head[h];
            png.head[h] = p + 1;
            // a match may run on past p, as deflate copies byte by byte, but not past what is in the ring
            if (c-- && end - c <= PNG_WINDOW)
            {
                unsigned max = end - p > 258 ? 258 : end - p;
                while (len < max && w[(c + len) & m] == w[(p + len) & m])
                    len++;
                dist = p - c;
            }
        }
        if (len >= 3)
        {
            PngMatch(len, dist);
            p += len;
        }
        else
            PngSymbol(w[p++ & m]);
    }
    png.pos = end;
}

static int PngPaeth(int a, int b, int c)
{
    int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    return (pa <= pb && pa <= pc) ? a : pb <= pc ? b : c;
}

// byte i of this row under filter f: 0 none, 1 sub (the byte to the left), 2 up, 3 average, 4 Paeth
static uint8_t PngFilter(int f, int i)
{
    int x = png.cur[i], a = i >= 3 ? png.cur[i - 3] : 0, b = png.prev[i], c = i >= 3 ? png.prev[i - 3] : 0;
    switch (f)
    {
    case 1:
        return x - a;
    case 2:
        return x - b;
    case 3:
        return x - ((a + b) >> 1);
    case 4:
        return x - PngPaeth(a, b, c);
    }
    return x;
}

/* start the file: the signature, the header (8-bit RGB) and the start of the zlib stream;
   false without the memory, and then nothing is held */
static bool PngBegin(FILE *file, int width, int height)
{
    static const uint8_t signature[8] = {137, 'P', 'N', 'G', '\r', '\n', 26, '\n'};
    memset(&png, 0, sizeof(png));
    png.file = file;
    png.rowbytes = width * 3;
    png.prev = calloc(1, png.rowbytes);
    png.cur = malloc(png.rowbytes);
    png.win = malloc(PNG_WINDOW);
    png.head = calloc(1 << PNG_HASHBITS, sizeof(uint32_t));
    png.out = malloc(8 + PNG_IDAT);
    if (!png.prev || !png.cur || !png.win || !png.head || !png.out) return false;
    png.adler1 = 1;
    fwrite(signature, 1, 8, file);
    uint8_t *h = png.out + 8;
    PngPut32(h, width);
    PngPut32(h + 4, height);
    h[8] = 8;                    // bits per sample
    h[9] = 2;                    // RGB
    h[10] = h[11] = h[12] = 0;   // deflate, the five filters, not interlaced
    PngChunk(png.out, "IHDR", 13);
    PngByte(0x78);               // zlib: deflate with a 32 KB window
    PngByte(0x01);               // no dictionary, and the check bits
    PngBits(1, 1);               // the last block
    PngBits(1, 2);               // of the fixed Huffman codes
    return true;
}

/* add a row of the picture: the surface's pixels, their alpha left out */
static void PngRow(const uint32_t *pixels)
{
    const uint32_t m = PNG_WINDOW - 1;
    int n = png.rowbytes, best = 0;
    uint32_t sum[5] = {0, 0, 0, 0, 0};
    for (int i = 0; i < n; i += 3)
    {
        const uint32_t pixel = pixels[i / 3];
        png.cur[i] = pixel >> 16;
        png.cur[i + 1] = pixel >> 8;
        png.cur[i + 2] = pixel;
    }
    for (int i = 0; i < n; i++)
    {
        int x = png.cur[i], a = i >= 3 ? png.cur[i - 3] : 0, b = png.prev[i], c = i >= 3 ? png.prev[i - 3] : 0;
        sum[0] += abs((int8_t)x);
        sum[1] += abs((int8_t)(x - a));
        sum[2] += abs((int8_t)(x - b));
        sum[3] += abs((int8_t)(x - ((a + b) >> 1)));
        sum[4] += abs((int8_t)(x - PngPaeth(a, b, c)));
    }
    for (int f = 1; f < 5; f++)
        if (sum[f] < sum[best])
            best = f;
    uint32_t p = png.pos, a = png.adler1, b = png.adler2;
    png.win[p++ & m] = best;
    for (int i = 0; i < n; i++)
        png.win[p++ & m] = PngFilter(best, i);
    // Adler-32, reduced at least every 5552 bytes, the most that cannot overflow 32 bits
    for (uint32_t q = png.pos; q < p;)
    {
        uint32_t k = p - q > 5552 ? q + 5552 : p;
        for (; q < k; q++)
        {
            a += png.win[q & m];
            b += a;
        }
        a %= 65521;
        b %= 65521;
    }
    png.adler1 = a;
    png.adler2 = b;
    PngDeflate(p);
    uint8_t *t = png.prev;
    png.prev = png.cur;
    png.cur = t;
}

/* finish the file: the end of the block, the Adler-32, the last IDAT and the IEND chunk */
static void PngEnd(void)
{
    uint32_t adler = png.adler2 << 16 | png.adler1;
    PngSymbol(256);
    if (png.nbits)
        PngBits(0, 8 - png.nbits);
    PngByte(adler >> 24);
    PngByte(adler >> 16);
    PngByte(adler >> 8);
    PngByte(adler);
    if (png.outlen)
        PngChunk(png.out, "IDAT", png.outlen);
    PngChunk(png.out, "IEND", 0);
}

static void PngFree(void)
{
    free(png.prev);
    free(png.cur);
    free(png.win);
    free(png.head);
    free(png.out);
}

MmResult png_save(const MmSurface *surface, const char *filename, int x, int y, int width, int height) {
    if (!surface || surface->type == kGraphicsNone) return kGraphicsInvalidReadSurface;
    if (width <= 0 || height <= 0 || width > PNG_MAX_WIDTH) return kImageTooLarge;
    if (x < 0 || y < 0 || x + (int64_t) width > surface->width
            || y + (int64_t) height > surface->height) return kImageTooLarge;

    char name[STRINGSIZE];
    if (FAILED(cstring_cpy(name, filename, sizeof(name)))) return kFilenameTooLong;
    if (cstring_casecmp(path_get_extension(name), ".png") != 0
            && FAILED(cstring_cat(name, ".png", sizeof(name)))) return kFilenameTooLong;

    const int fnbr = streamio_find_free();
    ON_FAILURE_RETURN(streamio_open(name, "wb", fnbr));

    MmResult result = kOk;
    if (PngBegin(file_table[fnbr].file_ptr, width, height)) {
        for (int row = y; row < y + height; ++row) {
            PngRow(surface->pixels + (size_t) row * surface->width + x);
        }
        PngEnd();
        if (ferror(png.file)) result = errno ? errno : kGraphicsSaveBitmapFailed;
    } else {
        result = kOutOfMemory;
    }
    PngFree();
    const MmResult closed = streamio_close(fnbr);
    return FAILED(result) ? result : closed;
}
