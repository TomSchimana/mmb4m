/*-*****************************************************************************

MMBasic for Linux (MMB4L)

screenshot.c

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

// Print Screen and Ctrl-\, as on the PicoMite and the Colour Maximite 2.

#include <stdlib.h>
#include <time.h>

#include "features.h"
#include "file_private.h"
#include "graphics.h"
#include "image.h"
#include "mmb4l.h"
#include "mmtime.h"
#include "options.h"
#include "path.h"
#include "png_save.h"
#include "screenshot.h"
#include "utility.h"

void screenshot_take(void) {
    // PNG, but BMP where a PicoMite is simulated, as there.
    bool png = mmb_options.printscreen_format == kPrintScreenPng;
    if (mmb_options.printscreen_format == kPrintScreenDefault) {
        png = mmb_features.has_cmd_page
                || (mmb_features.graphics_type != kGraphicsTypePicomiteHdmi
                    && mmb_features.graphics_type != kGraphicsTypePicomiteLcd
                    && mmb_features.graphics_type != kGraphicsTypePicomiteVga);
    }

    char stamp[32];
    const time_t now = NANOSECONDS_TO_SECONDS(mmtime_clock_ns());
    strftime(stamp, sizeof(stamp), "SCREEN_%Y%m%d_%H%M%S", localtime(&now));

    // A second save within a second gets _1, _2 ... rather than overwrite the first.
    char name[48];
    for (int n = 0; ; ++n) {
        if (n == 100) return;
        if (n == 0) {
            snprintf(name, sizeof(name), "%s.%s", stamp, png ? "png" : "bmp");
        } else {
            snprintf(name, sizeof(name), "%s_%d.%s", stamp, n, png ? "png" : "bmp");
        }
        if (!path_exists(name)) break;
    }

    // Without a free file number the save would stop the program, and leak the copy.
    int fnbr = 1;
    while (fnbr <= MAXOPENFILES && file_table[fnbr].type != fet_closed) ++fnbr;
    if (fnbr > MAXOPENFILES) return;

    MmSurface screen;
    if (FAILED(graphics_snapshot(&screen))) return;
    if (png) {
        (void) png_save(&screen, name, 0, 0, screen.width, screen.height);
    } else {
        (void) image_save_bmp(&screen, name, kBmpFormat24bpp, 0, 0, screen.width, screen.height);
    }
    free(screen.pixels);
}
