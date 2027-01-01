/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_line.c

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

#include <string.h>

#include "../common/error.h"
#include "../common/graphics.h"
#include "../common/mmb4l.h"
#include "../common/utility.h"
#include "../core/MMBasic.h"
#include "../core/tokentbl.h"

#define HRes  graphics_current->width
#define VRes  graphics_current->height

/** LINE [(x1, y1)] - (x2, y2) [, colour] [, B | BF], with OPTION LEGACY ON. */
static MmResult cmd_line_legacy(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc < 1) return kSyntax;
    int x1 = graphics_legacy_x, y1 = graphics_legacy_y, x2, y2;
    const char *q = argv[0];
    skipspace(q);
    if (tokenfunction(tokentbl_peek(q)) != op_subtract) graphics_get_legacy_point(&q, &x1, &y1);
    const FunctionToken minus = tokentbl_read(&q);
    if (tokenfunction(minus) != op_subtract) return kSyntax;
    skipspace(q);
    graphics_get_legacy_point(&q, &x2, &y2);
    const MmGraphicsColour colour = has_arg(2) ? graphics_get_colour(argv[2], RGB_BLACK) : graphics_fcolour;
    graphics_legacy_x = x2;
    graphics_legacy_y = y2;
    if (argc == 5 && strpbrk(argv[4], "bB")) {
        const bool fill = strpbrk(argv[4], "fF") != NULL;
        return graphics_draw_box(graphics_current, x1, y1, x2, y2, 1, colour, fill ? colour : -1);
    }
    return graphics_draw_line(graphics_current, x1, y1, x2, y2, 1, colour);
}

/** LINE PLOT ydata() [, nbr] [, xstart] [, xinc] [, ystart] [, yinc] [, colour] */
static MmResult cmd_line_plot(const char *p) {
    const int hres = graphics_current->width;
    int n = 0;
    MMINTEGER *y1ptr;
    MMFLOAT *y1fptr;
    int xs = 0, xinc = 1;
    int ys = 0, yinc = 1;
    getargs(&p, 13, DELIM_COMMA);
    getargaddress(argv[0], &y1ptr, &y1fptr, &n);
    if (n == 1) ERROR_ARG_NOT_ARRAY(1);
    int nc = n;
    if (argc >= 3 && *argv[2]) nc = getint(argv[2], 1, hres - 1);
    if (nc > n) nc = n;
    if (argc >= 5 && *argv[4]) xs = getint(argv[4], 0, hres - 1);
    if (argc >= 7 && *argv[6]) xinc = getint(argv[6], 1, hres - 1);
    if (argc >= 9 && *argv[8]) ys = getint(argv[8], mmb_options.base, n - 2 + mmb_options.base) - mmb_options.base;
    if (argc >= 11 && *argv[10]) yinc = getint(argv[10], 1, n - 1);
    int w = 1;  // setup the defaults
    MmGraphicsColour colour = (argc == 13) ? graphics_get_colour(argv[12], RGB_BLACK) : graphics_fcolour;
    GRAPHICS_NEED_SURFACE();

    MmResult result = kOk;
    for (int i = 0; SUCCEEDED(result) && i < nc - 1; ++i) {
        int y = ys + yinc * i;
        // fixed in PicoMite 49ca0ac
        // y indexes the array: the point and the next one must lie inside it.
        if (y + yinc >= n) break;
        int x1 = xs + i * xinc;
        int y1 = (y1fptr == NULL ? y1ptr[y] : (int)y1fptr[y]);
        if (y1 < 0) y1 = 0;
        if (y1 >= VRes) y1 = VRes - 1;
        int x2 = xs + (i + 1) * xinc;
        int y2 = (y1fptr == NULL ? y1ptr[y + yinc] : (int)y1fptr[y + yinc]);
        if (x1 >= HRes) break;  // can only get worse so stop now
        if (x2 >= HRes) x2 = HRes - 1;
        if (y2 < 0) y2 = 0;
        if (y2 >= VRes) y2 = VRes - 1;
        result = graphics_draw_line(graphics_current, x1, y1, x2, y2, w, colour);
    }
    return result;
}

/** LINE GRAPH x(), y() [, colour] */
static MmResult cmd_line_graph(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 3 && argc != 5) return kArgumentCount;

    MMINTEGER *px = NULL; // Pointer to x-coordinates (if INTEGER).
    MMFLOAT *pfx = NULL; // Pointer to x-coordinates (if FLOAT).
    int nx = 0; // Number of x-coordinates.
    getargaddress(argv[0], &px, &pfx, &nx);
    if (nx < 3) return mmresult_ex(kInvalidArray, "X Dimensions %d", nx);

    MMINTEGER *py = NULL; // Pointer to y-coordinates (if INTEGER).
    MMFLOAT *pfy = NULL; // Pointer to y-coordinates (if FLOAT).
    int ny = 0; // Number of y-coordinates.
    getargaddress(argv[2], &py, &pfy, &ny);
    if (ny != nx) return mmresult_ex(kInvalidArray, "Y Dimensions %d", ny);

    MmGraphicsColour c = (argc == 5) ? graphics_get_colour(argv[4], RGB_BLACK) : graphics_fcolour;

    MmResult result = kOk;
    for (int i = 0; SUCCEEDED(result) && i < nx - 1; ++i) {
        result = graphics_draw_line(
            graphics_current,
            pfx ? (int) pfx[i] : (int) px[i],
            pfy ? (int) pfy[i] : (int) py[i],
            pfx ? (int) pfx[i + 1] : (int) px[i + 1],
            pfy ? (int) pfy[i + 1] : (int) py[i + 1], 1, c);
    }
    return result;
}

/** LINE AA x1, y1, x2, y2 [, width [, colour]] */
static MmResult cmd_line_aa(const char *p) {
    MMFLOAT x1, y1, x2, y2;
    getargs(&p, 11, DELIM_COMMA);
    if (argc < 7) return kArgumentCount;
    x1 = getnumber(argv[0]);
    y1 = getnumber(argv[2]);
    x2 = getnumber(argv[4]);
    y2 = getnumber(argv[6]);
    int width = (argc > 7 && *argv[8]) ? getint(argv[8], 1, 100) : 1;
    MmGraphicsColour colour = (argc == 11)
            ? graphics_get_colour(argv[10], RGB_BLACK)
            : graphics_fcolour;
    return graphics_draw_aa_line(graphics_current, x1, y1, x2, y2, width, colour);
}

/**
 * LINE x1, y1, x2, y2 [, width [, colour]]
 * LINE x1(), y1(), x2(), y2() [, width [, colour]]
 *   - width and colour may optionally be arrays.
 */
static MmResult cmd_line_default(const char *p) {
    int n = 0;
    MMINTEGER *x1ptr = NULL, *y1ptr = NULL, *x2ptr = NULL, *y2ptr = NULL;
    MMFLOAT *x1fptr = NULL, *y1fptr = NULL, *x2fptr = NULL, *y2fptr = NULL;

    getargs(&cmdline, 11, DELIM_COMMA);
    const bool is_picomite = graphics_is_picomite();
    if (!(argc & 1) || argc < (is_picomite ? 3 : 7)) return kArgumentCount;
    getargaddress(argv[0], &x1ptr, &x1fptr, &n);
    if (n != 1) {
        if (argc < 7) return kArgumentCount;
        getargaddress(argv[2], &y1ptr, &y1fptr, &n);
        getargaddress(argv[4], &x2ptr, &x2fptr, &n);
        getargaddress(argv[6], &y2ptr, &y2fptr, &n);
    }

    if (n == 1) {
        int x1 = getinteger(argv[0]);
        int y1 = getinteger(argv[2]);
        int x2, y2;
        if (is_picomite) {
            // fixed in CMM2 d172eaa0
            // LINE x1, y1 [, x2] [, y2]: what is left out is the print position, which goes
            // to x1, y1, and to the end of a line that starts there.
            // A FUNCTION in an argument can move that position, or take the surface away.
            x2 = has_arg(4) ? getinteger(argv[4]) : 0;
            GRAPHICS_NEED_SURFACE();
            if (!has_arg(4)) {
                x2 = graphics_current->cursor_x;
                graphics_current->cursor_x = x1;
            }
            y2 = has_arg(6) ? getinteger(argv[6]) : 0;
            GRAPHICS_NEED_SURFACE();
            if (!has_arg(6)) {
                y2 = graphics_current->cursor_y;
                graphics_current->cursor_y = y1;
            }
            if (x1 == graphics_current->cursor_x && y1 == graphics_current->cursor_y) {
                graphics_current->cursor_x = x2;
                graphics_current->cursor_y = y2;
            }
        } else {
            x2 = getinteger(argv[4]);
            y2 = getinteger(argv[6]);
        }
        int w = (argc > 7 && *argv[8]) ? getint(argv[8], -100, 100) : 1;
        MmGraphicsColour colour = (argc == 11) ? graphics_get_colour(argv[10], RGB_BLACK) : graphics_fcolour;
        return graphics_draw_line(graphics_current, x1, y1, x2, y2, w, colour);
    } else {
        int nc = 0, nw = 0;
        MMINTEGER *wptr = NULL, *cptr = NULL;
        int w = 1;
        MmGraphicsColour colour = graphics_fcolour;
        MMFLOAT *wfptr = NULL, *cfptr = NULL;
        if (argc > 7 && *argv[8]) {
            getargaddress(argv[8], &wptr, &wfptr, &nw);
            if (nw == 1) {
                w = getint(argv[8], -100, 100);
                // fixed in PicoMite 6aa8870
                if (w == 0) return kOk;  // width 0 draws nothing
            } else if (nw > 1) {
                if (nw > 1 && nw < n) n = nw;  // adjust the dimensionality
                for (int i = 0; i < nw; i++) {
                    w = (wfptr == NULL ? wptr[i] : (int)wfptr[i]);
                    if (w < -100 || w > 100) ERROR_INVALID_INTEGER_RANGE(w, -100, 100);
                }
            }
        }
        if (argc == 11) {
            getargaddress(argv[10], &cptr, &cfptr, &nc);
            if (nc == 1) {
                colour = graphics_get_colour(argv[10], RGB_BLACK);
            } else if (nc > 1) {
                if (nc > 1 && nc < n) n = nc;  // adjust the dimensionality
                for (int i = 0; i < nc; i++) {
                    colour = graphics_colour_at(cptr, cfptr, i);
                    if (colour < RGB_BLACK || colour > RGB_WHITE) {
                        ERROR_INVALID_INTEGER_RANGE(colour, RGB_BLACK, RGB_WHITE);
                    }
                }
            }
        }
        int x1, y1, x2, y2;
        MmResult result = kOk;
        for (int i = 0; SUCCEEDED(result) && i < n; i++) {
            x1 = x1fptr ? (int) x1fptr[i] : x1ptr[i];
            y1 = y1fptr ? (int) y1fptr[i] : y1ptr[i];
            x2 = x2fptr ? (int) x2fptr[i] : x2ptr[i];
            y2 = y2fptr ? (int) y2fptr[i] : y2ptr[i];
            if (nw > 1) w = wfptr ? (int32_t) wfptr[i] : wptr[i];
            if (nc > 1) colour = graphics_colour_at(cptr, cfptr, i);
            // fixed in PicoMite 6aa8870
            if (w) result = graphics_draw_line(graphics_current, x1, y1, x2, y2, w, colour);
        }
        return result;
    }
}

void cmd_line(void) {
    if (!graphics_current) error_throw(kGraphicsInvalidWriteSurface);

    MmResult result = kOk;
    const char *p;
    if (graphics_legacy) {
        result = cmd_line_legacy(cmdline);
    } else if ((p = checkstring(cmdline, "PLOT"))) {
        result = cmd_line_plot(p);
    } else if ((p = checkstring(cmdline, "GRAPH"))) {
        result = cmd_line_graph(p);
    } else if ((p = checkstring(cmdline, "AA"))) {
        result = cmd_line_aa(p);
    } else {
        result = cmd_line_default(cmdline);
    }
    ON_FAILURE_ERROR(result);
}
