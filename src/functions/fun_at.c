/*-*****************************************************************************

MMBasic for Linux (MMB4L)

fun_at.c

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

#include <limits.h>

#include "../common/mmb4l.h"
#include "../common/display.h"
#include "../common/error.h"
#include "../common/graphics.h"
#include "../core/commandtbl.h"

void fun_at_internal(bool pixel) {
    getargs(&ep, pixel ? 5 : 3, DELIM_COMMA);

    if (commandfunction(cmdtoken) != cmd_print) ERROR_INVALID("function");
    if (pixel ? argc < 1 : argc != 3) ERROR_ARGUMENT_COUNT;

    int x = getint(argv[0], INT_MIN, INT_MAX);
    int y = 0;
    const bool has_y = argc >= 3 && (!pixel || *argv[2]);
    if (has_y) {
        y = getint(argv[2], INT_MIN, INT_MAX);
    } else {
        int old_x;
        ON_FAILURE_ERROR(display_get_cursor_pos(true, &old_x, &y));  // it stays in its row
        if (y < 0) y = 0;  // OPTION CONSOLE NONE has no cursor
    }
    if (pixel) display_print_mode(argc == 5 ? (int) getint(argv[4], 0, 7) : 0);

    if (x < 0) ERROR_INVALID("x-coordinate");
    if (y < 0) ERROR_INVALID("y-coordinate");

    if (pixel && has_y && graphics_current) y = max(0, graphics_row(graphics_current, y));

    ON_FAILURE_ERROR(display_set_cursor_pos(pixel, x, y));
    ON_FAILURE_ERROR(display_get_cursor_pos(true, &display_at.x, &display_at.y));
    display_at.set = true;

    targ = T_STR;
    sret = GetTempStrMemory();
    sret[0] = '\0';
}

void fun_at(void) {
    fun_at_internal(true);
}
