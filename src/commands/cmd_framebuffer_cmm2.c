/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_framebuffer_cmm2.c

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

// The Colour Maximite 2's FRAMEBUFFER: one surface larger than the screen, the "world",
// drawn on like a page and shown a window of at a time, and a backup of it.

#include <string.h>

#include "../common/graphics.h"
#include "../common/mmb4l.h"
#include "../common/parse.h"
#include "../common/utility.h"
#include "cmd_framebuffer_cmm2.h"
#include "cmd_framebuffer_warp.h"

#define WORLD_MAX_WIDTH   4096
#define WORLD_MAX_HEIGHT  2048

static MmResult get_world(MmSurface **world) {
    if (!graphics_surface_exists(GRAPHICS_SURFACE_WORLD)) {
        return mmresult_ex(kError, "Framebuffer not created");
    }
    *world = &graphics_surfaces[GRAPHICS_SURFACE_WORLD];
    return kOk;
}

static bool is_written(MmSurfaceId id) {
    return graphics_current && graphics_current->id == id;
}

/** Copies a rectangle between surfaces, the caller having checked that it is on both. */
static void copy_rect(const MmSurface *src, int sx, int sy, MmSurface *dst, int dx, int dy,
                      int w, int h) {
    for (int y = 0; y < h; y++) {
        memcpy(dst->pixels + (size_t) (dy + y) * dst->width + dx,
               src->pixels + (size_t) (sy + y) * src->width + sx, w * sizeof(uint32_t));
    }
    dst->dirty = true;
}

/** FRAMEBUFFER CREATE [width] [, height] */
static MmResult framebuffer_create(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (is_written(GRAPHICS_SURFACE_WORLD)) {
        return mmresult_ex(kError, "Framebuffer is set for write");
    }
    const int min_w = graphics_current ? graphics_current->width : graphics_surfaces[0].width;
    const int min_h = graphics_current ? graphics_current->height : graphics_surfaces[0].height;
    const int w = has_arg(0) ? getint(argv[0], min_w, WORLD_MAX_WIDTH) : min_w;
    const int h = has_arg(2) ? getint(argv[2], min_h, WORLD_MAX_HEIGHT) : min_h;
    if (is_written(GRAPHICS_SURFACE_WORLD)) {  // by a FUNCTION in an argument
        return mmresult_ex(kError, "Framebuffer is set for write");
    }

    for (MmSurfaceId id = GRAPHICS_SURFACE_WORLD_BACKUP; id <= GRAPHICS_SURFACE_WORLD; id++) {
        if (graphics_surface_exists(id)) {
            ON_FAILURE_RETURN(graphics_surface_destroy(&graphics_surfaces[id]));
        }
    }
    // Made small and then given its size: it can be wider than a window can.
    ON_FAILURE_RETURN(graphics_buffer_create(GRAPHICS_SURFACE_WORLD, 8, 8));
    return graphics_page_resize(GRAPHICS_SURFACE_WORLD, w, h);
}

/** FRAMEBUFFER WRITE [F | N] */
static MmResult framebuffer_write(const char *p) {
    skipspace(p);
    MmSurfaceId id = GRAPHICS_SURFACE_WORLD;
    if (!parse_is_end(p)) {
        const char *letter = checkstring(p, "N") ? "N" : checkstring(p, "F") ? "F" : NULL;
        if (!letter) letter = getCstring(p);
        if (strcasecmp(letter, "N") == 0) {
            id = 0;
        } else if (strcasecmp(letter, "F") != 0) {
            return kSyntax;
        }
    }
    MmSurface *world;
    if (id == GRAPHICS_SURFACE_WORLD) ON_FAILURE_RETURN(get_world(&world));
    return graphics_surface_write(id);
}

/** FRAMEBUFFER CLOSE */
static MmResult framebuffer_close(const char *p) {
    skipspace(p);
    if (!parse_is_end(p)) return kUnexpectedText;
    MmSurface *world;
    ON_FAILURE_RETURN(get_world(&world));
    if (is_written(GRAPHICS_SURFACE_WORLD)) {
        return mmresult_ex(kError, "Framebuffer is set for write");
    }
    if (graphics_surface_exists(GRAPHICS_SURFACE_WORLD_BACKUP)) {
        ON_FAILURE_RETURN(graphics_surface_destroy(
                &graphics_surfaces[GRAPHICS_SURFACE_WORLD_BACKUP]));
    }
    return graphics_surface_destroy(world);
}

/** FRAMEBUFFER BACKUP */
static MmResult framebuffer_backup(const char *p) {
    skipspace(p);
    if (!parse_is_end(p)) return kUnexpectedText;
    MmSurface *world;
    ON_FAILURE_RETURN(get_world(&world));
    if (!graphics_surface_exists(GRAPHICS_SURFACE_WORLD_BACKUP)) {
        ON_FAILURE_RETURN(graphics_buffer_create(GRAPHICS_SURFACE_WORLD_BACKUP, 8, 8));
    }
    MmSurface *backup = &graphics_surfaces[GRAPHICS_SURFACE_WORLD_BACKUP];
    ON_FAILURE_RETURN(graphics_page_resize(backup->id, world->width, world->height));
    copy_rect(world, 0, 0, backup, 0, 0, world->width, world->height);
    return kOk;
}

/** FRAMEBUFFER RESTORE [x, y, w, h] */
static MmResult framebuffer_restore(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    if (argc != 0 && argc != 7) return kArgumentCount;
    MmSurface *world;
    ON_FAILURE_RETURN(get_world(&world));
    if (!graphics_surface_exists(GRAPHICS_SURFACE_WORLD_BACKUP)) {
        return mmresult_ex(kError, "Framebuffer backup not created");
    }
    const MmSurface *backup = &graphics_surfaces[GRAPHICS_SURFACE_WORLD_BACKUP];
    int x = 0, y = 0, w = world->width, h = world->height;
    if (argc) {
        w = getint(argv[4], 1, world->width);
        h = getint(argv[6], 1, world->height);
        x = getint(argv[0], 0, world->width - w);
        y = getint(argv[2], 0, world->height - h);
    }
    // Again: a FUNCTION in an argument can have closed or remade them.
    if (!graphics_surface_exists(GRAPHICS_SURFACE_WORLD)
            || !graphics_surface_exists(GRAPHICS_SURFACE_WORLD_BACKUP)
            || x + w > min(world->width, backup->width)
            || y + h > min(world->height, backup->height)) {
        return kGraphicsSurfaceSizeMismatch;
    }
    copy_rect(backup, x, graphics_top_row(backup, y, h), world, x,
              graphics_top_row(world, y, h), w, h);
    return kOk;
}

/** FRAMEBUFFER WINDOW x, y, page [, I | B] */
static MmResult framebuffer_window(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    if (argc != 5 && argc != 7) return kArgumentCount;
    if (!graphics_surface_exists(GRAPHICS_SURFACE_WORLD)) {
        return mmresult_ex(kError, "World not created");
    }
    const MmSurface *world = &graphics_surfaces[GRAPHICS_SURFACE_WORLD];
    MmSurfaceId page_id = -1;
    ON_FAILURE_RETURN(parse_write_page(argv[4], &page_id));
    MmSurface *page = &graphics_surfaces[page_id];
    if (page->width > world->width || page->height > world->height) {
        return kGraphicsSurfaceSizeMismatch;
    }
    const int x = getint(argv[0], 0, world->width - page->width);
    const int y = getint(argv[2], 0, world->height - page->height);
    // B waits for the frame blanking; I copies in the background there, here at once.
    if (argc == 7 && !checkstring(argv[6], "I") && !checkstring(argv[6], "B")) return kSyntax;
    if (argc == 7 && checkstring(argv[6], "B")) frame_wait();
    // Again: a FUNCTION in an argument can have closed or resized them.
    if (!graphics_surface_exists(GRAPHICS_SURFACE_WORLD) || !graphics_surface_exists(page_id)
            || x + page->width > world->width || y + page->height > world->height) {
        return kGraphicsSurfaceSizeMismatch;
    }
    copy_rect(world, x, graphics_top_row(world, y, page->height), page, 0, 0, page->width,
              page->height);
    return kOk;
}

void cmd_framebuffer_cmm2(void) {
    MmResult result = kOk;
    const char *p;
    if ((p = checkstring(cmdline, "CREATE"))) {
        result = framebuffer_create(p);
    } else if ((p = checkstring(cmdline, "WRITE"))) {
        result = framebuffer_write(p);
    } else if ((p = checkstring(cmdline, "CLOSE"))) {
        result = framebuffer_close(p);
    } else if ((p = checkstring(cmdline, "BACKUP"))) {
        result = framebuffer_backup(p);
    } else if ((p = checkstring(cmdline, "RESTORE"))) {
        result = framebuffer_restore(p);
    } else if ((p = checkstring(cmdline, "WINDOW"))) {
        result = framebuffer_window(p);
    } else if ((p = checkstring(cmdline, "WAIT"))) {
        skipspace(p);
        if (parse_is_end(p)) {
            frame_wait();
        } else {
            result = kUnexpectedText;
        }
    } else if ((p = checkstring(cmdline, "WARPH"))) {
        result = framebuffer_warp(p, false, false);
    } else if ((p = checkstring(cmdline, "WARPV"))) {
        result = framebuffer_warp(p, true, false);
    } else if ((p = checkstring(cmdline, "SPAN"))) {
        result = framebuffer_span(p, false);
    } else if ((p = checkstring(cmdline, "AFFINE"))) {
        result = framebuffer_affine(p, false);
    } else {
        ERROR_UNKNOWN_SUBCOMMAND("FRAMEBUFFER");
    }
    ON_FAILURE_ERROR(result);
}
