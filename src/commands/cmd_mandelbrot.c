/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_mandelbrot.c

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

#include <SDL.h>

#include "../common/error.h"
#include "../common/graphics.h"
#include "../common/mmb4l.h"
#include "../common/utility.h"
#include "../core/MMBasic.h"

// Version 8's numbers: 8 bits before the point, 24 behind it.
#define MB_FRAC  24
#define MB_ONE   (1 << MB_FRAC)
#define MB_FOUR  (4 << MB_FRAC)

/** The view MANDELBROT keeps from one command to the next; a scale of 0 is none yet. */
static struct {
    int32_t centre_r;
    int32_t centre_i;
    int32_t scale;    // units per pixel
    int max_iter;
} view;

static int32_t mandelbrot_clamp(int64_t value) {
    return value > INT32_MAX ? INT32_MAX : value < INT32_MIN ? INT32_MIN : (int32_t) value;
}

/** The whole set on the surface written to. */
static void mandelbrot_reset(void) {
    const double across = 3.5 / graphics_current->width;
    const double down = 3.0 / graphics_current->height;
    view.centre_r = -MB_ONE / 2;
    view.centre_i = 0;
    view.scale = max(1, (int32_t) ((across > down ? across : down) * MB_ONE));
    view.max_iter = 64;
}

static MmResult mandelbrot_draw(void) {
    static const MmGraphicsColour PALETTE[16] = {
            RGB_BLUE, RGB_COBALT, RGB_CERULEAN, RGB_CYAN,
            RGB_MIDGREEN, RGB_GREEN, RGB_MYRTLE, RGB_YELLOW,
            RGB_BROWN, RGB_RUST, RGB_RED, RGB_MAGENTA,
            RGB_FUCHSIA, RGB_LILAC, RGB_WHITE, RGB_BLUE };
    GRAPHICS_NEED_SURFACE();
    const int width = graphics_current->width;
    const int height = graphics_current->height;
    const int64_t left = view.centre_r - (int64_t) view.scale * (width / 2);
    const int64_t top = view.centre_i - (int64_t) view.scale * (height / 2);

    for (int y = 0; y < height; ++y) {
        const int64_t ci = top + (int64_t) view.scale * y;
        for (int x = 0; x < width; ++x) {
            const int64_t cr = left + (int64_t) view.scale * x;
            int iter = 0;
            if (cr > MB_FOUR || cr < -MB_FOUR || ci > MB_FOUR || ci < -MB_FOUR) {
                iter = 1;  // gone after one step, whose square has no room
            } else {
                int64_t zr = 0, zi = 0;
                while (iter < view.max_iter) {
                    const int64_t zr2 = (zr * zr) >> MB_FRAC;
                    const int64_t zi2 = (zi * zi) >> MB_FRAC;
                    if (zr2 + zi2 > MB_FOUR) break;
                    zi = ((zr * zi) >> (MB_FRAC - 1)) + ci;
                    zr = zr2 - zi2 + cr;
                    iter++;
                }
            }
            const MmResult result = graphics_draw_pixel(graphics_current, x, y,
                    iter >= view.max_iter ? RGB_BLACK : PALETTE[iter & 15]);
            if (FAILED(result)) return result;
        }
        perform_background_tasks();  // a break, and the window shows the lines drawn
    }
    return kOk;
}

/**
 * MANDELBROT [maxiter]
 * MANDELBROT DRAW [maxiter] | PAN dx, dy | ZOOM factor | CENTRE x, y | RESET
 *   - the Mandelbrot set over the whole surface written to, in 16 colours.
 */
void cmd_mandelbrot(void) {
    if (!graphics_current) error_throw(kGraphicsInvalidWriteSurface);
    if (view.scale == 0) mandelbrot_reset();

    const char *p;
    if ((p = checkstring(cmdline, "PAN"))) {
        getargs(&p, 3, DELIM_COMMA);
        if (argc != 3) ERROR_ARGUMENT_COUNT;
        const int dx = getinteger(argv[0]);
        const int dy = getinteger(argv[2]);
        view.centre_r = mandelbrot_clamp(view.centre_r + (int64_t) view.scale * dx);
        view.centre_i = mandelbrot_clamp(view.centre_i + (int64_t) view.scale * dy);
    } else if ((p = checkstring(cmdline, "ZOOM"))) {
        const MMFLOAT factor = getnumber(p);
        if (!(factor > 0)) error_throw_ex(kError, "Zoom factor must be > 0");
        const double scale = view.scale / factor;
        view.scale = scale < 1 ? 1 : scale > INT32_MAX ? INT32_MAX : (int32_t) scale;
    } else if ((p = checkstring(cmdline, "CENTRE")) || (p = checkstring(cmdline, "CENTER"))) {
        getargs(&p, 3, DELIM_COMMA);
        if (argc != 3) ERROR_ARGUMENT_COUNT;
        const int width = graphics_current->width, height = graphics_current->height;
        const int x = getint(argv[0], 0, width - 1);
        const int y = getint(argv[2], 0, height - 1);
        view.centre_r = mandelbrot_clamp(view.centre_r
                + (int64_t) view.scale * (x - width / 2));
        view.centre_i = mandelbrot_clamp(view.centre_i
                + (int64_t) view.scale * (y - height / 2));
    } else if (checkstring(cmdline, "RESET")) {
        mandelbrot_reset();
        return;
    } else {
        p = checkstring(cmdline, "DRAW");
        if (!p) p = cmdline;
        skipspace(p);
        if (!parse_is_end(p)) view.max_iter = getint(p, 1, 10000);
    }
    ON_FAILURE_ERROR(mandelbrot_draw());
}
