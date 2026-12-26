/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_mode.c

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

#include "../common/mmb4l.h"
#include "../common/graphics.h"
#include "../common/error.h"
#include "../common/gui.h"
#include "../common/interrupt.h"
#include "../common/parse.h"
#include "../common/utility.h"
#include "../core/thread.h"

/**
 * MODE mode [, colour_depth [, background [, interrupt]]]
 *
 * @param  colour_depth  On the real CMM2 this is the colour depth (8, 12, 16 or 32) of the video
 *                       page.
 *                       In MMB4L all the "video pages" are 32-bit and only the values 12 and 32
 *                       have any meaning (the same as MMB4W). A value of 12 makes MMB4L simulate
 *                       a three layer CMM2 display:
 *                         page/surface 1 -- top
 *                         page/surface 0
 *                         background     -- bottom
 *                       Pixels in the higher layer overwrite those in the lower levels as defined
 *                       by the transparency/alpha levels of the individual pixels.
 * @param  background    Colour of background layer when colour_depth == 12.
 * @param  interrupt     Unused by MMB4L; on the real CMM2 this is an interrupt routine called at
 *                       the start of frame blanking.
 */
static MmResult cmd_mode_cmm2(void) {
    getargs(&cmdline, 7, DELIM_COMMA);
    if ((argc % 2 == 0) || argc < 1) return kArgumentCount;

    const unsigned mode = getint(argv[0], MIN_CMM2_MODE, MAX_CMM2_MODE);
    // Without a depth the CMM2's is 8 bits.
    const unsigned bits = has_arg(2) ? getint(argv[2], 1, 32) : 8;
    if (graphics_legacy && bits != 8) return mmresult_ex(kError, "Display must be in 8-bit mode for legacy use");
    const MmGraphicsColour background = has_arg(4)
            ? graphics_get_colour(argv[4], RGB_BLACK)
            : RGB_BLACK;
    // 'interrupt' parameter is ignored by MMB4L.
    if (graphics_cmm2_is_mode(mode, bits)) return graphics_cmm2_mode_again(background);
    return graphics_set_mode_cmm2_bits(mode, bits, background);
}

static MmResult cmd_mode_picomite_hdmi(void) {
    getargs(&cmdline, 1, DELIM_COMMA);
    if (argc != 1) return kArgumentCount;

    const unsigned mode = getint(argv[0], MIN_PICOMITE_HDMI_MODE, MAX_PICOMITE_HDMI_MODE);
    return graphics_set_mode(mode, 32, RGB_BLACK);
}

static MmResult cmd_mode_picomite_vga(void) {
    getargs(&cmdline, 1, DELIM_COMMA);
    if (argc != 1) return kArgumentCount;

    const unsigned mode = getint(argv[0], MIN_PICOMITE_VGA_MODE, MAX_PICOMITE_VGA_MODE);
    return graphics_set_mode(mode, 32, RGB_BLACK);
}

/** What a new mode or resolution of the PicoMite takes with it. */
void mode_changed(void) {
    if (!mmb_features.has_cmd_page) {
        // The PicoMite's GUI starts anew; the CMM2 keeps its controls.
        gui_reset();
        interrupt_disable(kInterruptGuiDown);
        interrupt_disable(kInterruptGuiUp);
    }
    thread_screen_reset();
}

/** RESOLUTION name [, speed], the PicoMite's with HDMI: MODE 1 in it. The speed only for 640x480, as there. */
void cmd_resolution(void) {
    if (mmb_features.graphics_type != kGraphicsTypePicomiteHdmi || mmb_features.has_cmd_page) {
        ERROR_NOT_SUPPORTED_ON_PLATFORM;
    }
    getargs(&cmdline, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) ERROR_SYNTAX;
    const int resolution = graphics_hdmi_find_resolution(argv[0]);
    if (argc == 3) {
        if (resolution != 0) ERROR_SYNTAX;
        const int speed = getint(argv[2], 252000, 496000);
        if (speed != 252000 && speed != 315000 && speed != 378000 && speed != 472000 && speed != 496000) {
            error_throw_ex(kError, "Invalid speed");
        }
    }
    if (resolution < 0) error_throw_legacy("Invalid resolution");
    ON_FAILURE_ERROR(graphics_hdmi_set_resolution(resolution));
    mode_changed();
}

void cmd_mode(void) {
    // The PicoMite's SSD1963 panel, buffered or not.
    if (checkstring(cmdline, "400") || checkstring(cmdline, "800")) ERROR_NOT_SUPPORTED_ON_PLATFORM;
    if (!mmb_features.has_cmd_mode) {
        // Name the devices that have MODE instead of only refusing.
        error_throw_ex(kError, "Unsupported on current device/platform. MODE needs "
                       "mmbasic -s CMM2, MMB4W, PicoMiteVGA, PicoMiteVGAUSB or PicoMiteHDMI");
        return;
    }

    MmResult result = kOk;
    // The CMM2 shows a PicoMite's display in some of its modes.
    switch (mmb_features.has_cmd_page ? kGraphicsTypeCmm2 : mmb_features.graphics_type) {
        case kGraphicsTypeCmm2:
            result = cmd_mode_cmm2();
            break;

        case kGraphicsTypePicomiteHdmi:
            result = cmd_mode_picomite_hdmi();
            break;

        case kGraphicsTypePicomiteVga:
            result = cmd_mode_picomite_vga();
            break;

        default:
            result = INTERNAL_FAULT_EX("invalid GraphicsType: %d", mmb_features.graphics_type);
            break;
    }
    ON_FAILURE_ERROR(result);
    mode_changed();
}
