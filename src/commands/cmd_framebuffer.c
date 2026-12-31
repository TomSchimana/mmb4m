/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_framebuffer.c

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

#include "../common/cstring.h"
#include "../common/graphics.h"
#include "../common/mmb4l.h"
#include "../common/mmtime.h"
#include "../common/parse.h"
#include "../common/utility.h"
#include "cmd_framebuffer_cmm2.h"
#include "cmd_framebuffer_warp.h"

/** Is this one of the PicoMites whose screen is an LCD panel? */
static inline bool is_lcd(void) {
    return mmb_features.graphics_type == kGraphicsTypePicomiteLcd;
}

/** Closes one buffer; closing the one that is written to goes back to N. */
static MmResult close_buffer(MmSurfaceId id) {
    MmSurface *surface = &graphics_surfaces[id];
    if (surface->type == kGraphicsNone) return kOk;
    if (graphics_current == surface) {
        ON_FAILURE_RETURN(graphics_surface_write(GRAPHICS_SURFACE_N));
    }
    // The screen is made afresh, without the layer that was on it.
    graphics_surfaces[GRAPHICS_SURFACE_N].dirty = true;
    return graphics_surface_destroy(surface);
}

/** FRAMEBUFFER CLOSE [ F | L | T | 2 ] */
static MmResult cmd_framebuffer_close(const char *p) {
    skipspace(p);
    if (parse_is_end(p)) {
        ON_FAILURE_RETURN(close_buffer(GRAPHICS_SURFACE_F));
        ON_FAILURE_RETURN(close_buffer(GRAPHICS_SURFACE_L));
        ON_FAILURE_RETURN(close_buffer(GRAPHICS_SURFACE_T));
        return close_buffer(GRAPHICS_SURFACE_F2);
    }
    MmSurfaceId page_id = -1;
    ON_FAILURE_RETURN(parse_framebuffer(p, &page_id));
    return page_id == GRAPHICS_SURFACE_N ? kGraphicsInvalidSurface : close_buffer(page_id);
}

/** FRAMEBUFFER COPY from, to [, B] */
static MmResult cmd_framebuffer_copy(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 3 && argc != 5) return kArgumentCount;

    MmSurfaceId src_id = -1;
    MmResult result = parse_framebuffer(argv[0], &src_id);
    if (result == kGraphicsInvalidSurface) result = kGraphicsInvalidReadSurface;
    if (FAILED(result)) return result;
    MmSurface* src_surface = &graphics_surfaces[src_id];

    MmSurfaceId dst_id = -1;
    result = parse_framebuffer(argv[2], &dst_id);
    if (result == kGraphicsInvalidSurface) result = kGraphicsInvalidWriteSurface;
    if (FAILED(result)) return result;
    MmSurface* dst_surface = &graphics_surfaces[dst_id];

    // B waits for the frame blanking; on an LCD it copies in the background, here at once.
    bool wait = false;
    if (argc == 5) {
        const char *tp;
        if ((tp = checkstring(argv[4], "B"))) {
            wait = !is_lcd();
        } else { // Allow string expression.
            const char *s= getCstring(argv[4]);
            if (cstring_casecmp(s, "B") == 0) {
                wait = !is_lcd();
            } else {
                return kSyntax;
            }
        }
    }

    if (src_surface->width != dst_surface->width || src_surface->height != dst_surface->height) {
        return kGraphicsSurfaceSizeMismatch;
    }

    if (src_surface == dst_surface) {
        return kGraphicsReadAndWriteSurfaceSame;
    }

    if (wait) frame_wait();
    return graphics_blit(0, 0, 0, 0, src_surface->width, src_surface->height, src_surface,
                         dst_surface, 0x0, -1);
}

/** FRAMEBUFFER CREATE [ 2 ] */
static MmResult cmd_framebuffer_create(const char *p) {
    MmSurfaceId id = GRAPHICS_SURFACE_F;
    const char *p2;
    if ((p2 = checkstring(p, "2"))) {
        id = GRAPHICS_SURFACE_F2;
        p = p2;
    }
    skipspace(p);
    if (!parse_is_end(p)) return kUnexpectedText;
    return graphics_buffer_create(
        id,
        graphics_surfaces[GRAPHICS_SURFACE_N].width,
        graphics_surfaces[GRAPHICS_SURFACE_N].height);
}

/**
 * The transparent colour of a layer or of MERGE: 0 to 15 in the modes of 16 colours; in the
 * HDMI modes 4 an RGB colour and 5 an RGB332 one, 0 to 255.
 */
MmGraphicsColour framebuffer_transparent(const char *p) {
    if (mmb_features.graphics_type == kGraphicsTypePicomiteHdmi) {
        if (graphics_mode == 4) return graphics_get_colour(p, RGB_BLACK);
        if (graphics_mode == 5) {
            return graphics_rgb332_colour(getint(p, 0, 255));
        }
    }
    return GRAPHICS_RGB121_COLOURS[getint(p, 0, 15)];
}

/** FRAMEBUFFER LAYER [TOP] [transparent] */
static MmResult cmd_framebuffer_layer(const char *p, MmSurfaceId id) {
    if (id == GRAPHICS_SURFACE_T) {
        if (is_lcd()) return kUnsupportedOnCurrentDevice;
        if (graphics_mode == 1) return mmresult_ex(kInvalidMode, "Invalid for this screen mode");
    }
    skipspace(p);
    MmGraphicsColour transparent = parse_is_end(p) ? RGB_BLACK : framebuffer_transparent(p);
    if (graphics_mode == 1 && !is_lcd()) transparent = RGB_BLACK;  // two colours, what is set shows

    ON_FAILURE_RETURN(graphics_buffer_create(
        id,
        graphics_surfaces[GRAPHICS_SURFACE_N].width,
        graphics_surfaces[GRAPHICS_SURFACE_N].height));

    MmSurface *layer = &graphics_surfaces[id];
    layer->transparent = transparent;
    return graphics_draw_rectangle(layer, 0, 0, layer->width - 1, layer->height - 1,
                                   layer->transparent);
}

/**
 * What FRAMEBUFFER MERGE and BLIT MERGE do on an LCD panel: merge L over F onto the screen.
 *
 * @param  mode  NULL, or B: once, R: again and again, A: no more.
 *               B is done at once, as there is no second core to leave it to.
 * @param  rate  NULL, or the milliseconds between two merges of R.
 */
MmResult framebuffer_merge_lcd(int x, int y, int w, int h, MmGraphicsColour transparent,
                               const char *mode, const char *rate) {
    const bool again = mode && checkstring(mode, "R");
    const uint32_t interval = again && rate ? getint(rate, 0, 10 * 60 * 1000) : 0;
    if (!graphics_surface_exists(GRAPHICS_SURFACE_L)
            || !graphics_surface_exists(GRAPHICS_SURFACE_F)) {
        return kGraphicsInvalidReadSurface;
    }
    if (again) {
        // The screen is the merge's from here on.
        if (graphics_current && graphics_current->id == GRAPHICS_SURFACE_N) {
            ON_FAILURE_RETURN(graphics_surface_write(GRAPHICS_SURFACE_F));
        }
        graphics_merge_start(x, y, w, h, transparent, interval);
        return kOk;
    }
    if (mode && checkstring(mode, "A")) {
        graphics_merge_stop();
        return kOk;
    }
    if (mode && !checkstring(mode, "B")) return kSyntax;
    return graphics_merge(GRAPHICS_SURFACE_L, x, y, w, h, transparent);
}

/**
 * FRAMEBUFFER MERGE [colour [, mode [, update rate]]]  LCD: L over F, onto the screen
 * FRAMEBUFFER MERGE [colour [, B]]                     VGA and HDMI: 2 over F, into N
 */
static MmResult cmd_framebuffer_merge(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc == 2 || argc == 4) return kArgumentCount;

    if (is_lcd()) {
        const MmGraphicsColour transparent = has_arg(0) ? framebuffer_transparent(argv[0]) : RGB_BLACK;
        const int w = graphics_surfaces[GRAPHICS_SURFACE_N].width;
        const int h = graphics_surfaces[GRAPHICS_SURFACE_N].height;
        return framebuffer_merge_lcd(0, 0, w, h, transparent,
                                     has_arg(2) ? argv[2] : NULL, has_arg(4) ? argv[4] : NULL);
    }

    if (argc > 3) return kArgumentCount;
    if (has_arg(2) && !checkstring(argv[2], "B")) return kSyntax;
    // Mode 1 has two colours and no transparent one: what is set in either buffer is set.
    const MmGraphicsColour transparent =
            has_arg(0) && graphics_mode != 1 ? framebuffer_transparent(argv[0]) : RGB_BLACK;
    if (has_arg(2)) frame_wait();
    const int w = graphics_surfaces[GRAPHICS_SURFACE_N].width;
    const int h = graphics_surfaces[GRAPHICS_SURFACE_N].height;
    return graphics_merge(GRAPHICS_SURFACE_F2, 0, 0, w, h, transparent);
}

/** FRAMEBUFFER SYNC: waits for the next merge of MERGE ,R, 100 ms at most. */
static MmResult cmd_framebuffer_sync(const char *p) {
    if (!is_lcd()) return kUnsupportedOnCurrentDevice;
    skipspace(p);
    if (!parse_is_end(p)) return kUnexpectedText;
    const uint32_t count = graphics_merge_count();
    const int64_t end = mmtime_now_ns() + MILLISECONDS_TO_NANOSECONDS(100);
    while (graphics_merge_is_running() && graphics_merge_count() == count
            && mmtime_now_ns() < end) {
        perform_background_tasks();
        mmtime_sleep_ns(MICROSECONDS_TO_NANOSECONDS(100));
    }
    return kOk;
}

/** FRAMEBUFFER WAIT */
static MmResult cmd_framebuffer_wait(const char *p) {
    skipspace(p);
    if (!parse_is_end(p)) return kUnexpectedText;
    frame_wait();
    return kOk;
}

/** FRAMEBUFFER WRITE {N|F|L|T|2} */
static MmResult cmd_framebuffer_write(const char *p) {
    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) return kArgumentCount;

    MmSurfaceId dst_id = -1;
    MmResult result = parse_framebuffer(argv[0], &dst_id);
    if (result == kGraphicsInvalidSurface) result = kGraphicsInvalidWriteSurface;
    if (SUCCEEDED(result) && dst_id == GRAPHICS_SURFACE_N && graphics_merge_is_running()) {
        return mmresult_ex(kError, "Display in use for merged operation");
    }
    if (SUCCEEDED(result)) result = graphics_surface_write(dst_id);
    return result;
}

void cmd_framebuffer(void) {
    if (mmb_features.has_cmd_page && !mmb_features.has_cmd_framebuffer) {  // the Colour Maximite 2 and MMB4W have their own
        cmd_framebuffer_cmm2();
        return;
    }
    if (!mmb_features.has_cmd_framebuffer) ON_FAILURE_ERROR(kUnsupportedOnCurrentDevice);

    MmResult result = kOk;
    const char *p;
    if ((p = checkstring(cmdline, "AFFINE"))) {
        result = framebuffer_affine(p, false);
    } else if ((p = checkstring(cmdline, "CLOSE"))) {
        result = cmd_framebuffer_close(p);
    } else if ((p = checkstring(cmdline, "COPY"))) {
        result = cmd_framebuffer_copy(p);
    } else if ((p = checkstring(cmdline, "CREATE"))) {
        result = cmd_framebuffer_create(p);
    } else if ((p = checkstring(cmdline, "LAYER TOP"))) {
        result = cmd_framebuffer_layer(p, GRAPHICS_SURFACE_T);
    } else if ((p = checkstring(cmdline, "LAYER"))) {
        result = cmd_framebuffer_layer(p, GRAPHICS_SURFACE_L);
    } else if ((p = checkstring(cmdline, "MERGE"))) {
        result = cmd_framebuffer_merge(p);
    } else if ((p = checkstring(cmdline, "SPAN"))) {
        result = framebuffer_span(p, false);
    } else if ((p = checkstring(cmdline, "SYNC"))) {
        result = cmd_framebuffer_sync(p);
    } else if ((p = checkstring(cmdline, "WAIT"))) {
        result = cmd_framebuffer_wait(p);
    } else if ((p = checkstring(cmdline, "WARPH"))) {
        result = framebuffer_warp(p, false, false);
    } else if ((p = checkstring(cmdline, "WARPV"))) {
        result = framebuffer_warp(p, true, false);
    } else if ((p = checkstring(cmdline, "WRITE"))) {
        result = cmd_framebuffer_write(p);
    } else {
        ERROR_UNKNOWN_SUBCOMMAND("FRAMEBUFFER");
    }
    ON_FAILURE_ERROR(result);
}
