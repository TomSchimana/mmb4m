/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_image.c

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

#include "../common/mmb4l.h"
#include "../core/maths.h"
#include "../core/Commands.h"
#include "../core/context.h"
#include "../core/thread.h"
#include "../common/features.h"
#include "../common/bmp_save.h"
#include "../common/graphics.h"
#include "../common/image.h"
#include "../common/cstring.h"
#include "../common/parse.h"
#include "../common/png_save.h"
#include "../common/path.h"
#include "../common/program.h"
#include "../common/screen_memory.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

/**
 * SAVE [COMPRESSED|IMAGE|1BPP|24BPP|32BPP|RGB121|RGB121_RLE4|RGB222|
 *       RGB222_RLE8|RGB332|RGB332_RLE8|RGB555|RGB565]
 *      file$ [, x, y, w, h]
 */
static MmResult cmd_save_image(const char *p, BmpFormat format) {
    if (!graphics_current) return kGraphicsInvalidReadSurface;
    const int width = graphics_current->width, height = graphics_current->height;

    getargs(&p, 9, DELIM_COMMA);
    if (argc < 1 || argc > 9 || (argc % 2 == 0)) return kArgumentCount;

    char *filename = GetTempStrMemory();
    ON_FAILURE_RETURN(parse_filename(argv[0], filename, STRINGSIZE));

    const int x = has_arg(2) ? getinteger(argv[2]) : 0;
    const int y = has_arg(4) ? getinteger(argv[4]) : 0;
    const int w = has_arg(6) ? getinteger(argv[6]) : width;
    const int h = has_arg(8) ? getinteger(argv[8]) : height;
    if (!graphics_current) return kGraphicsInvalidReadSurface;

    if (format == kBmpFormatFewestColours) {
        return bmp_save(graphics_current, filename, x, graphics_top_row(graphics_current, y, h), w, h);
    }
    return image_save_bmp(graphics_current, filename, format, x,
                          graphics_top_row(graphics_current, y, h), w, h);
}

/**
 * SAVE JPG file$ [, x, y, w, h]
 */
static MmResult cmd_save_jpg(const char *p) {
    if (!graphics_current) return kGraphicsInvalidReadSurface;
    const int width = graphics_current->width, height = graphics_current->height;

    getargs(&p, 9, DELIM_COMMA);
    if (argc < 1 || argc > 9 || (argc % 2 == 0)) return kArgumentCount;

    char *filename = GetTempStrMemory();
    ON_FAILURE_RETURN(parse_filename(argv[0], filename, STRINGSIZE));

    const int x = has_arg(2) ? getinteger(argv[2]) : 0;
    const int y = has_arg(4) ? getinteger(argv[4]) : 0;
    const int w = has_arg(6) ? getinteger(argv[6]) : width;
    const int h = has_arg(8) ? getinteger(argv[8]) : height;
    if (!graphics_current) return kGraphicsInvalidReadSurface;

    return image_save_jpg(graphics_current, filename, x,
                          graphics_top_row(graphics_current, y, h), w, h, 100);
}

/**
 * SAVE PNG file$ [, x, y, w, h]
 */
static MmResult cmd_save_png(const char *p) {
    if (!graphics_current) return kGraphicsInvalidReadSurface;
    const int width = graphics_current->width, height = graphics_current->height;

    getargs(&p, 9, DELIM_COMMA);
    if (argc != 1 && argc != 9) return kArgumentCount;

    char *filename = GetTempStrMemory();
    ON_FAILURE_RETURN(parse_filename(argv[0], filename, STRINGSIZE));

    const int x = argc == 9 ? getint(argv[2], 0, width - 1) : 0;
    const int y = argc == 9 ? getint(argv[4], 0, height - 1) : 0;
    const int w = argc == 9 ? getint(argv[6], 1, width - x) : width;
    const int h = argc == 9 ? getint(argv[8], 1, height - y) : height;
    if (!graphics_current) return kGraphicsInvalidReadSurface;

    return png_save(graphics_current, filename, x, graphics_top_row(graphics_current, y, h), w, h);
}

/** SAVE DATA file$, address, nbytes: nbytes of memory from address on written to the file, as on the PicoMite. */
static MmResult cmd_save_data(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 5) return kArgumentCount;
    char *filename = GetTempStrMemory();
    ON_FAILURE_RETURN(parse_filename(argv[0], filename, STRINGSIZE));
    const uintptr_t address = get_peek_addr(argv[2]);
    const MMINTEGER n = getinteger(argv[4]);
    if (n < 0) return mmresult_ex(kError, "Number out of bounds");
    const char *from = (const char *) address;
    if (screen_memory_has(address)) {
        if (n > INT32_MAX) return kOutOfMemory;
        char *bytes = GetTempMemory(max(n, 1));
        memory_read(bytes, address, n);
        from = bytes;
    }
    FILE *f = fopen(filename, "wb");
    if (!f) return errno;
    const size_t written = fwrite(from, 1, n, f);
    if (fclose(f) != 0 || written != (size_t) n) return errno ? errno : kError;
    return kOk;
}

/**
 * SAVE file$: the program as loaded, written to file$ (".bas" added when it
 * has no extension), as on the PicoMite. The program here is its source file,
 * so that file is copied.
 */
static MmResult cmd_save_program(const char *p) {
    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) return mmresult_ex(kSyntax, "Unknown SAVE subcommand: %s", p);
    if (!*CurrentFile) return mmresult_ex(kError, "Nothing to save");
    char *filename = GetTempStrMemory();
    ON_FAILURE_RETURN(parse_filename(argv[0], filename, STRINGSIZE));
    if (strlen(path_get_extension(filename)) == 0) {
        ON_FAILURE_RETURN(cstring_cat(filename, ".bas", STRINGSIZE));
    }
    FILE *in = fopen(CurrentFile, "rb");
    if (!in) return errno;
    FILE *out = fopen(filename, "wb");
    if (!out) {
        const int e = errno;
        fclose(in);
        return e;
    }
    char buf[4096];
    size_t n;
    MmResult result = kOk;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            result = errno;
            break;
        }
    }
    fclose(in);
    if (fclose(out) != 0 && result == kOk) result = errno;
    return result;
}

Context *mmb_saved_context = NULL;  // SAVE CONTEXT's

void cmd_save(void) {
    MmResult result = kOk;
    const char *p;
    if ((p = checkstring(cmdline, "PERSISTENT"))) {
        // As on the PicoMite: a number MM.PERSISTENT gives back after RUN, NEW
        // and the end of a program; there it survives a restart, here it lasts
        // until MMBasic itself ends.
        mmb_persistent = getinteger(p);
        return;
    } else if ((p = checkstring(cmdline, "COMPRESSED IMAGE"))) {
        result = cmd_save_image(p, kBmpFormatFewestColours);
    } else if ((p = checkstring(cmdline, "IMAGE"))) {
        result = cmd_save_image(p, kBmpFormatFewestColours);
    } else if ((p = checkstring(cmdline, "1BPP"))) {
        result = cmd_save_image(p, kBmpFormat1bpp);
    } else if ((p = checkstring(cmdline, "RGB121"))) {
        result = cmd_save_image(p, kBmpFormat4bppRgb121);
    } else if ((p = checkstring(cmdline, "RGB121_RLE4"))) {
        result = cmd_save_image(p, kBmpFormat4bppRgb121Rle4);
    } else if ((p = checkstring(cmdline, "RGB222"))) {
        result = cmd_save_image(p, kBmpFormat8bppRgb222);
    } else if ((p = checkstring(cmdline, "RGB222_RLE8"))) {
        result = cmd_save_image(p, kBmpFormat8bppRgb222Rle8);
    } else if ((p = checkstring(cmdline, "RGB332"))) {
        result = cmd_save_image(p, kBmpFormat8bppRgb332);
    } else if ((p = checkstring(cmdline, "RGB332_RLE8"))) {
        result = cmd_save_image(p, kBmpFormat8bppRgb332Rle8);
    } else if ((p = checkstring(cmdline, "RGB555"))) {
        result = cmd_save_image(p, kBmpFormat16bppRgb555);
    } else if ((p = checkstring(cmdline, "RGB565"))) {
        result = cmd_save_image(p, kBmpFormat16bppRgb565);
    } else if ((p = checkstring(cmdline, "24BPP"))) {
        result = cmd_save_image(p, kBmpFormat24bpp);
    } else if ((p = checkstring(cmdline, "32BPP"))) {
        result = cmd_save_image(p, kBmpFormat32bpp);
    } else if ((p = checkstring(cmdline, "JPG"))) {
        result = cmd_save_jpg(p);
    } else if ((p = checkstring(cmdline, "DATA"))) {
        result = cmd_save_data(p);
    } else if ((p = checkstring(cmdline, "CONTEXT"))) {
        // SAVE CONTEXT [CLEAR], as in version 8: the variables are put aside
        // until LOAD CONTEXT, in memory; CLEAR then erases them.
        const bool clear = checkstring(p, "CLEAR") != NULL;
        if (!clear && !parse_is_end(p)) ERROR_SYNTAX;
        thread_none();
        if (clear) {
            for (int i = 0; i < varcnt; i++) {
                if (vartbl[i].type != T_NOTYPE && vartbl[i].level == 0 && !static_is_live(i)) erase_check(i);
            }
        }
        ON_FAILURE_ERROR(context_save(&mmb_saved_context, false));
        if (clear) {
            // The locals of the SUB this is in stay, as on the CMM2, and its STATICs, which they point to.
            bool arrays = false;
            for (int i = varcnt - 1; i >= 0; i--) {
                if (vartbl[i].type == T_NOTYPE) continue;
                if (vartbl[i].level != 0 || static_is_live(i)) {
                    arrays = arrays || vartbl[i].dims[0] != 0;
                    continue;
                }
                variable_loops_end(i);
                vartbl_delete(i);
            }
            math_pid_check();
            if (!arrays) {  // one that stays keeps its OPTION BASE
                mmb_options.base = 0;
                DimUsed = false;
            }
        }
    } else if ((p = checkstring(cmdline, "PNG"))) {
        result = cmd_save_png(p);
    } else {
        result = cmd_save_program(cmdline);
    }
    ON_FAILURE_ERROR(result);
}
