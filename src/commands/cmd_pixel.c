/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_pixel.c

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

/** PIXEL(x, y) = colour, with OPTION LEGACY ON. */
static MmResult cmd_pixel_legacy(const char *p) {
    int x, y;
    skipspace(p);
    graphics_get_legacy_point(&p, &x, &y);
    const FunctionToken equal = tokentbl_read(&p);
    if (tokenfunction(equal) != op_equal) return kSyntax;
    const MmGraphicsColour colour = graphics_get_colour(p, RGB_BLACK);
    graphics_legacy_x = x;
    graphics_legacy_y = y;
    return graphics_draw_pixel(graphics_current, x, y, colour);
}

/**
 * PIXEL x, y [, colour]
 * PIXEL x(), y() [, colour]
 *   - colour may optionally be an array.
 */
static MmResult cmd_pixel_default(const char *p) {
    int n = 0, nc = 0;
    MMINTEGER *x1ptr = NULL, *y1ptr = NULL, *cptr = NULL;
    MMFLOAT *x1fptr = NULL, *y1fptr = NULL, *cfptr = NULL;

    getargs(&cmdline, 5, DELIM_COMMA);
    if (argc != 3 && argc != 5) return kArgumentCount;
    getargaddress(argv[0], &x1ptr, &x1fptr, &n);
    if (n != 1) getargaddress(argv[2], &y1ptr, &y1fptr, &n);

    MmResult result = kOk;
    if (n == 1) {  // just a single point
        const int x = getinteger(argv[0]);
        const int y = getinteger(argv[2]);
        // fixed in CMM2 d172eaa0
        // On a PicoMite PIXEL x, y, -1 draws nothing and moves the print position there.
        const MMINTEGER lowest = graphics_is_picomite() ? -1 : 0;
        MmGraphicsColour colour = (argc == 5) ? graphics_get_colour(argv[4], lowest) : graphics_fcolour;
        if (colour == -1) {
            GRAPHICS_NEED_SURFACE();  // a FUNCTION in an argument can take it away
            graphics_current->cursor_x = x;
            graphics_current->cursor_y = y;
            return kOk;
        }
        result = graphics_draw_pixel(graphics_current, x, y, colour);
    } else {
        MmGraphicsColour colour = graphics_fcolour;
        if (argc == 5) {
            getargaddress(argv[4], &cptr, &cfptr, &nc);
            if (nc == 1)
                colour = graphics_get_colour(argv[4], RGB_BLACK);
            else if (nc > 1) {
                if (nc < n) n = nc;  // adjust the dimensionality
                for (int i = 0; i < nc; i++) {
                    colour = graphics_colour_at(cptr, cfptr, i);
                    if (colour < RGB_BLACK || colour > RGB_WHITE) {
                        ERROR_INVALID_INTEGER_RANGE(colour, RGB_BLACK, RGB_WHITE);
                    }
                }
            }
        }
        for (int i = 0; SUCCEEDED(result) && i < n; ++i) {
            const int x = (x1fptr == NULL ? x1ptr[i] : (int)x1fptr[i]);
            const int y = (y1fptr == NULL ? y1ptr[i] : (int)y1fptr[i]);
            if (nc > 1) colour = graphics_colour_at(cptr, cfptr, i);
            result = graphics_draw_pixel(graphics_current, x, y, colour);
        }
    }

    return result;
}

/** PIXEL FILL x, y, colour: the CMM2's FILL without a border. */
static MmResult cmd_pixel_fill(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 5) return kArgumentCount;
    const MMINTEGER x = getinteger(argv[0]);
    const MMINTEGER y = getinteger(argv[2]);
    const MmGraphicsColour colour = graphics_get_colour(argv[4], RGB_BLACK);
    // Now: a FUNCTION in an argument can change the surface.
    if (!graphics_current) return kGraphicsInvalidWriteSurface;
    int_check(x, 0, graphics_current->width - 1);
    int_check(y, 0, graphics_current->height - 1);
    return graphics_fill(graphics_current, x, y, colour, -1);
}

void cmd_pixel(void) {
    if (!graphics_current) error_throw(kGraphicsInvalidWriteSurface);

    MmResult result = kOk;
    const char *p;
    if ((p = checkstring(cmdline, "FILL"))) {
        result = cmd_pixel_fill(p);
    } else if (graphics_legacy) {
        result = cmd_pixel_legacy(cmdline);
    } else {
        result = cmd_pixel_default(cmdline);
    }
    ON_FAILURE_ERROR(result);
}
