/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_colour.c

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

#include <string.h>

#include "../common/error.h"
#include "../common/graphics.h"
#include "../common/mmb4l.h"
#include "../common/utility.h"
#include "../core/maths.h"

static MmGraphicsColour getColour(char *p, bool allow_minus) {
    // if (CMM1) {
    // 	colour = getint((unsigned char *)c,(minus ? -1: 0),15);
    // 	if (colour>=0) colour = CMM1map[colour];
    // }
    return graphics_get_colour(p, allow_minus ? -1 : (MMINTEGER) RGB_BLACK);
}

/**
 * COLOUR MAP in(), out() [, map()]
 *   - each element of in(), 0 to 15, becomes that colour of the PicoMite's 16, or of map().
 */
static void colour_map(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 3 && argc != 5) ERROR_ARGUMENT_COUNT;

    MMFLOAT *in_float = NULL, *out_float = NULL, *map_float = NULL;
    int64_t *in_int = NULL, *out_int = NULL, *map_int = NULL;
    MmGraphicsColour map[16];
    memcpy(map, GRAPHICS_RGB121_COLOURS, sizeof(map));

    const int count = parsenumberarray(argv[0], &in_float, &in_int, 1, 1, NULL, false);
    if (parsenumberarray(argv[2], &out_float, &out_int, 2, 1, NULL, true) != count) {
        ERROR_ARRAY_SIZE_MISMATCH;
    }
    if (argc == 5) {
        if (parsenumberarray(argv[4], &map_float, &map_int, 3, 1, NULL, false) != 16) {
            error_throw_ex(kError, "Array size not 16 elements");
        }
        for (int i = 0; i < 16; ++i) {
            const MMINTEGER colour = map_int ? map_int[i] : (MMINTEGER) map_float[i];
            if (colour < RGB_BLACK || colour > RGB_WHITE) {
                ERROR_INVALID_INTEGER_RANGE(colour, RGB_BLACK, RGB_WHITE);
            }
            map[i] = colour;
        }
    }

    // All of in() is checked first, it can be the same array as out().
    for (int i = 0; i < count; ++i) {
        const MMINTEGER c = in_int ? in_int[i] : (MMINTEGER) in_float[i];
        if (c < 0 || c > 15) ERROR_INVALID_INTEGER_RANGE(c, 0, 15);
    }
    for (int i = 0; i < count; ++i) {
        const MmGraphicsColour colour = map[in_int ? in_int[i] : (MMINTEGER) in_float[i]];
        if (out_int) {
            out_int[i] = colour;
        } else {
            out_float[i] = (MMFLOAT) colour;
        }
    }
}

/** COLOUR MAP under the PicoMite's -s, where it is a keyword of its own. */
void cmd_colour_map(void) {
    colour_map(cmdline);
}

/** COLOUR foreground [, background] */
void cmd_colour(void) {
    const char *p = checkstring(cmdline, "MAP");
    if (p) {
        colour_map(p);
        return;
    }
    getargs(&cmdline, 3, DELIM_COMMA);
    if (argc % 2 != 1 ) ON_FAILURE_ERROR(kArgumentCount);
    // Both first: a FUNCTION in the second would draw with, or change, the first.
    const MmGraphicsColour fcolour = getColour(argv[0], false);
    const MmGraphicsColour bcolour = has_arg(2) ? getColour(argv[2], false) : graphics_bcolour;
    graphics_fcolour = fcolour;
    if (has_arg(2)) graphics_bcolour = bcolour;
}
