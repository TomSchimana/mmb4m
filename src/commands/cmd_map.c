/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_map.c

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

// MAP, MAP(, TILE: the colours the screen shows, see common/screen_colours.h.

#include "../common/features.h"
#include "../common/graphics.h"
#include "../common/mmb4l.h"
#include "../common/screen_colours.h"
#include "../common/utility.h"
#include "../core/tokentbl.h"

/** The palette of the current screen mode. */
static MmResult get_palette(PaletteKind *kind) {
    switch (mmb_features.graphics_type) {
        case kGraphicsTypeCmm2:
            if (!graphics_cmm2_is_8_bit()) {
                return mmresult_ex(kInvalidMode, "Set the 8-bit colour depth to use MAP");
            }
            *kind = kPalette256;
            return kOk;
        case kGraphicsTypePicomiteHdmi:
        case kGraphicsTypePicomiteVga:
            if (graphics_mode == 2 || graphics_mode == 3) {
                *kind = kPalette16;
            } else if (graphics_mode == 5) {
                *kind = kPalette256;
            } else {
                return mmresult_ex(kInvalidMode, "Invalid for this screen mode");
            }
            return kOk;
        default:
            return kUnsupportedOnCurrentDevice;
    }
}

static void show_screen(void) {
    if (graphics_surface_exists(0)) graphics_surfaces[0].dirty = true;
}

/** MAP(n) = rgb% */
void cmd_map_entry(void) {
    PaletteKind kind;
    ON_FAILURE_ERROR(get_palette(&kind));
    getargs(&cmdline, 1, DELIM_COMMA);
    if (argc != 1) ERROR_ARGUMENT_COUNT;
    const int n = getint(argv[0], 0, kind == kPalette16 ? 15 : 255);
    cmdline = GetAssignedValue(cmdline);
    screen_colours_map(kind, n, graphics_get_colour(cmdline, RGB_BLACK));
}

/** rgb% = MAP(n) */
void fun_map(void) {
    PaletteKind kind;
    if (mmb_features.graphics_type == kGraphicsTypeCmm2) {
        // Any colour depth but this one will do, unlike for MAP(n) =
        const unsigned bits = graphics_cmm2_get_bits();
        if (bits == 1) ON_FAILURE_ERROR(mmresult_ex(kInvalidMode, "Invalid for this screen mode"));
        kind = bits == 4 ? kPalette16 : kPalette256;
    } else {
        ON_FAILURE_ERROR(get_palette(&kind));
    }
    const int n = getint(ep, 0, kind == kPalette16 ? 15 : 255);  // sets targ too
    targ = T_INT;
    iret = screen_colours_default(kind, n);
}

/** The first 'count' entries, or the CMM1's, shown at once. */
static void set_colours(PaletteKind kind, int first, int count, const uint32_t *colours) {
    for (int i = 0; i < count; i++) screen_colours_map(kind, first + i, colours[i]);
}

/** MAP n = rgb%, the older form of MAP(n) = */
static bool map_entry_without_brackets(PaletteKind kind) {
    const char *p = cmdline, *equals = NULL;
    while (*p && !equals) {
        const char *at = p;
        if (tokentbl_read_text(&p) == tokenEQUAL) equals = at;
    }
    if (!equals || equals - cmdline >= STRINGSIZE) return false;
    char number[STRINGSIZE] = { 0 };
    memcpy(number, cmdline, equals - cmdline);
    const int n = getint(number, 0, kind == kPalette16 ? 15 : 255);
    screen_colours_map(kind, n, graphics_get_colour(p, RGB_BLACK));
    return true;
}

/** MAP {SET | RESET | GREYSCALE | GRAYSCALE | MAXIMITE} | n = rgb% */
void cmd_map(void) {
    PaletteKind kind;
    ON_FAILURE_ERROR(get_palette(&kind));
    const char *p;
    if ((p = checkstring(cmdline, "SET"))) {
        frame_wait();
        screen_colours_commit();
    } else if ((p = checkstring(cmdline, "RESET"))) {
        screen_colours_map_reset();
    } else if ((p = checkstring(cmdline, "GREYSCALE")) || (p = checkstring(cmdline, "GRAYSCALE"))) {
        if (kind == kPalette16) {
            for (int i = 0; i < 16; i++) screen_colours_map(kind, i, RGB(i * 17, i * 17, i * 17, 0xFF));
        } else {
            // Eight ramps of 32: grey, blue, green, cyan, red, magenta, yellow, grey.
            static const uint32_t ramps[8] = { 0xFFFFFF, 0x0000FF, 0x00FF00, 0x00FFFF,
                                               0xFF0000, 0xFF00FF, 0xFFFF00, 0xFFFFFF };
            for (int i = 0; i < 256; i++) {
                const uint32_t level = (i % 32) * 255 / 31;
                screen_colours_map(kind, i, ramps[i / 32] & (level * 0x010101));
            }
        }
        screen_colours_commit();
    } else if ((p = checkstring(cmdline, "MAXIMITE"))) {
        // The original Colour Maximite's colours, in the order of its numbers.
        static const uint32_t cmm1[16] = {
            0x000000, 0x0000FF, 0x00FF00, 0x00FFFF, 0xFF0000, 0xFF00FF, 0xFFFF00, 0xFFFFFF,
            0x004000, 0x0040FF, 0x008000, 0x0080FF, 0xFF4000, 0xFF40FF, 0xFF8000, 0xFF80FF };
        if (kind == kPalette16) {
            set_colours(kind, 0, 16, cmm1);
        } else {
            set_colours(kind, 0, 8, cmm1);
            set_colours(kind, 48, 8, cmm1);
        }
        screen_colours_commit();
    } else if (map_entry_without_brackets(kind)) {
        return;
    } else {
        ERROR_UNKNOWN_SUBCOMMAND("MAP");
    }
    skipspace(p);
    if (!parse_is_end(p)) ON_FAILURE_ERROR(kUnexpectedText);
    show_screen();
}

/** TILE x, y [, foreground] [, background] [, width] [, height] | RESET | HEIGHT h */
void cmd_tile(void) {
    if ((mmb_features.graphics_type != kGraphicsTypePicomiteVga
            && mmb_features.graphics_type != kGraphicsTypePicomiteHdmi) || graphics_mode != 1) {
        ON_FAILURE_ERROR(mmresult_ex(kInvalidMode, "Invalid for this screen mode"));
    }
    const int width = graphics_surfaces[0].width;
    const int height = graphics_surfaces[0].height;
    const char *p;
    if ((p = checkstring(cmdline, "RESET"))) {
        skipspace(p);
        if (!parse_is_end(p)) ON_FAILURE_ERROR(kUnexpectedText);
        screen_colours_tiles_reset();
    } else if ((p = checkstring(cmdline, "HEIGHT"))) {
        screen_colours_tile_height(getint(p, 8, height));
        if (graphics_current) ON_FAILURE_ERROR(graphics_cls(graphics_current, graphics_bcolour));
    } else {
        getargs(&cmdline, 11, DELIM_COMMA);
        if (argc < 5 || (argc % 2) == 0) ERROR_ARGUMENT_COUNT;
        const int columns = width / 8;
        const int rows = (height + screen_colours_get_tile_height() - 1)
                / screen_colours_get_tile_height();
        const int x = getint(argv[0], 0, columns - 1);
        const int y = getint(argv[2], 0, rows - 1);
        const int64_t fg = has_arg(4) ? graphics_get_colour(argv[4], RGB_BLACK) : -1;
        const int64_t bg = has_arg(6) ? graphics_get_colour(argv[6], RGB_BLACK) : -1;
        const int w = has_arg(8) ? getint(argv[8], 1, columns - x) : 1;
        const int h = has_arg(10) ? getint(argv[10], 1, rows - y) : 1;
        screen_colours_tile(x, y, w, h, fg, bg);
    }
    show_screen();
}
