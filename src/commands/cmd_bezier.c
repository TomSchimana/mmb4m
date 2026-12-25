/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_bezier.c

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


#include "../common/error.h"
#include "../common/graphics.h"
#include "../common/mmb4l.h"
#include "../common/utility.h"
#include "../core/maths.h"

#define BEZIER_MAX_POINTS  16
#define BEZIER_MAX_COORD   1000000

/**
 * BEZIER x%(), y%() [, n] [, colour]
 *   - the curve through the first and the last of n control points, pulled by those between.
 *   - without a colour it is white, on the CMM2 the foreground colour.
 */
void cmd_bezier(void) {
    if (!graphics_current) error_throw(kGraphicsInvalidWriteSurface);
    getargs(&cmdline, 7, DELIM_COMMA);
    if (argc < 3) ERROR_ARGUMENT_COUNT;

    int64_t *x = NULL, *y = NULL;
    const int count = parseintegerarray(argv[0], &x, 1, 1, NULL, false);
    if (parseintegerarray(argv[2], &y, 2, 1, NULL, false) != count) ERROR_ARRAY_SIZE_MISMATCH;
    const int n = has_arg(4) ? getint(argv[4], 2, count) : count;
    if (n > BEZIER_MAX_POINTS) {
        error_throw_ex(kError, "Too many points, maximum is %", BEZIER_MAX_POINTS);
    }
    for (int i = 0; i < n; ++i) {
        const int64_t c = (x[i] < -BEZIER_MAX_COORD || x[i] > BEZIER_MAX_COORD) ? x[i] : y[i];
        if (c < -BEZIER_MAX_COORD || c > BEZIER_MAX_COORD) {
            ERROR_INVALID_INTEGER_RANGE(c, -BEZIER_MAX_COORD, BEZIER_MAX_COORD);
        }
    }
    const MmGraphicsColour colour = has_arg(6)
            ? graphics_get_colour(argv[6], RGB_BLACK)
            : (mmb_options.simulate == kSimulateCmm2 ? graphics_fcolour : RGB_WHITE);

    ON_FAILURE_ERROR(graphics_draw_bezier(graphics_current, n, x, y, colour));
}
