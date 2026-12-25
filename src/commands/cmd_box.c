/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_box.c

Copyright 2021-2026 Geoff Graham, Peter Mather and Thomas Hugo Williams.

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
   be displayed on the console at startup (additional copyright messages may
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

#include "../common/error.h"
#include "../common/graphics.h"
#include "../common/mmb4l.h"
#include "../common/parse.h"
#include "../common/utility.h"

/**
 * BOX AND_PIXELS|OR_PIXELS|XOR_PIXELS x, y, w, h, colour [, src_id]
 *   - combines the pixels of the box with a colour, bit by bit.
 *   - with src_id they are read from that surface and the result is written to the current one.
 */
static void box_pixels(const char *p, GraphicsPixelOp op) {
    getargs(&p, 11, DELIM_COMMA);
    if (argc != 9 && argc != 11) ERROR_ARGUMENT_COUNT;
    const int x = getint(argv[0], INT32_MIN, INT32_MAX);
    const int y = getint(argv[2], INT32_MIN, INT32_MAX);
    const int w = getint(argv[4], INT32_MIN, INT32_MAX);
    const int h = getint(argv[6], INT32_MIN, INT32_MAX);
    const MmGraphicsColour colour = getint(argv[8], RGB_BLACK, RGB_WHITE);
    MmSurface *src = graphics_current;
    if (argc == 11) {
        MmSurfaceId src_id = -1;
        ON_FAILURE_ERROR(parse_read_page(argv[10], &src_id));
        src = &graphics_surfaces[src_id];
    }
    ON_FAILURE_ERROR(graphics_combine_pixels(src, graphics_current, x, y, w, h, colour, op));
}

/**
 * BOX x, y, w, h [, width] [, colour] [, fill]
 * BOX x(), y(), w, h [, width] [, colour] [, fill]
 *   - w, h, width, colour and fill may each be one value or an array.
 */
void cmd_box(void) {
    if (!graphics_current) error_throw(kGraphicsInvalidWriteSurface);

    const char *p;
    if ((p = checkstring(cmdline, "AND_PIXELS"))) {
        box_pixels(p, kPixelAnd);
        return;
    } else if ((p = checkstring(cmdline, "OR_PIXELS"))) {
        box_pixels(p, kPixelOr);
        return;
    } else if ((p = checkstring(cmdline, "XOR_PIXELS"))) {
        box_pixels(p, kPixelXor);
        return;
    }

    int x1, y1, wi = 0, h = 0, w = 0, n = 0, i, nc = 0, nw = 0, nf = 0, nwi = 0, nh = 0, hmod, wmod;
    MMINTEGER *x1ptr = NULL, *y1ptr = NULL, *wiptr = NULL, *hptr = NULL, *wptr = NULL, *cptr = NULL, *fptr = NULL;
    MMFLOAT *x1fptr = NULL, *y1fptr = NULL, *wifptr = NULL, *hfptr = NULL, *wfptr = NULL, *cfptr = NULL, *ffptr = NULL;
    getargs(&cmdline, 13, DELIM_COMMA);
    if (!(argc & 1) || argc < 7) ERROR_ARGUMENT_COUNT;
    getargaddress(argv[0], &x1ptr, &x1fptr, &n);
    if (n != 1) {
        getargaddress(argv[2], &y1ptr, &y1fptr, &n);
    }
    if (n == 1) {
        MmGraphicsColour c = graphics_fcolour;
        MmGraphicsColour f = -1;
        w = 1;
        x1 = getinteger(argv[0]);
        y1 = getinteger(argv[2]);
        wi = getinteger(argv[4]);
        h = getinteger(argv[6]);
        wmod = (wi > 0 ? -1 : 1);
        hmod = (h > 0 ? -1 : 1);
        if (argc > 7 && *argv[8]) w = getint(argv[8], 0, 100);
        if (argc > 9 && *argv[10]) c = getint(argv[10], RGB_BLACK, RGB_WHITE);
        if (argc == 13) f = getint(argv[12], -1, RGB_WHITE);
        if (wi != 0 && h != 0) {
            ON_FAILURE_ERROR(graphics_draw_box(graphics_current, x1, y1, x1 + wi + wmod,
                                               y1 + h + hmod, w, c, f));
        }
    } else {
        MmGraphicsColour c = graphics_fcolour;
        MmGraphicsColour f = -1;
        w = 1;
        getargaddress(argv[4], &wiptr, &wifptr, &nwi);
        if (nwi == 1) wi = getinteger(argv[4]);
        if (nwi > 1 && nwi < n) n = nwi;
        getargaddress(argv[6], &hptr, &hfptr, &nh);
        if (nh == 1) h = getinteger(argv[6]);
        if (nh > 1 && nh < n) n = nh;
        if (argc > 7 && *argv[8]) {
            getargaddress(argv[8], &wptr, &wfptr, &nw);
            if (nw == 1)
                w = getint(argv[8], 0, 100);
            else if (nw > 1) {
                if (nw > 1 && nw < n) n = nw;  // adjust the dimensionality
                for (i = 0; i < nw; i++) {
                    w = (wfptr == NULL ? wptr[i] : (int)wfptr[i]);
                    if (w < 0 || w > 100) ERROR_INVALID_INTEGER_RANGE(w, 0, 100);
                }
            }
        }
        if (argc > 9 && *argv[10]) {
            getargaddress(argv[10], &cptr, &cfptr, &nc);
            if (nc == 1)
                c = getint(argv[10], RGB_BLACK, RGB_WHITE);
            else if (nc > 1) {
                if (nc > 1 && nc < n) n = nc;  // adjust the dimensionality
                for (i = 0; i < nc; i++) {
                    c = (cfptr == NULL ? cptr[i] : (MmGraphicsColour) cfptr[i]);
                    if (c < RGB_BLACK || c > RGB_WHITE)
                        ERROR_INVALID_INTEGER_RANGE(c, RGB_BLACK, RGB_WHITE);
                }
            }
        }
        if (argc == 13) {
            getargaddress(argv[12], &fptr, &ffptr, &nf);
            if (nf == 1)
                f = getint(argv[12], RGB_BLACK, RGB_WHITE);
            else if (nf > 1) {
                if (nf > 1 && nf < n) n = nf;  // adjust the dimensionality
                for (i = 0; i < nf; i++) {
                    f = (ffptr == NULL ? fptr[i] : (int)ffptr[i]);
                    if (f < -1 || f > RGB_WHITE)
                        ERROR_INVALID_INTEGER_RANGE(f, -1, RGB_WHITE);
                }
            }
        }
        for (i = 0; i < n; i++) {
            x1 = (x1fptr == NULL ? x1ptr[i] : (int)x1fptr[i]);
            y1 = (y1fptr == NULL ? y1ptr[i] : (int)y1fptr[i]);
            if (nwi > 1) wi = (wifptr == NULL ? wiptr[i] : (int)wifptr[i]);
            if (nh > 1) h = (hfptr == NULL ? hptr[i] : (int)hfptr[i]);
            wmod = (wi > 0 ? -1 : 1);
            hmod = (h > 0 ? -1 : 1);
            if (nw > 1) w = (wfptr == NULL ? wptr[i] : (int)wfptr[i]);
            if (nc > 1) c = (cfptr == NULL ? cptr[i] : (int)cfptr[i]);
            if (nf > 1) f = (ffptr == NULL ? fptr[i] : (int)ffptr[i]);
            if (wi != 0 && h != 0)
                ON_FAILURE_ERROR(graphics_draw_box(graphics_current, x1, y1, x1 + wi + wmod,
                                                   y1 + h + hmod, w, c, f));
        }
    }
}
