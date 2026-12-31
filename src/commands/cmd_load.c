/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_load.c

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
#include "../core/MMBasic.h"
#include "../core/context.h"
#include "../common/error.h"
#include "../common/fonttbl.h"
#include "../common/gif.h"
#include "../common/graphics.h"
#include "../common/image.h"
#include "../common/parse.h"
#include "../common/path.h"
#include "../common/program.h"
#include "../common/screen_memory.h"
#include "../common/utility.h"
#include "../core/commandtbl.h"
#include "../core/thread.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/**
 * The row of an image's top: 0, the top of the surface, without an argument, whichever way y
 * counts. An image hangs below its y with OPTION Y_AXIS UP too, as on the CMM2.
 */
static int load_top(const char *arg) {
    if (!arg) return 0;
    const int y = getinteger(arg);
    return graphics_current ? graphics_row(graphics_current, y) : y;
}

/**
 * LOAD BMP file$ [, x] [, y] [, mode] [, xoffset] [, yoffset]
 * LOAD IMAGE file$ [, x] [, y] [, mode] [, xoffset] [, yoffset]
 *   - mode is the PicoMite's dither for a display of few colours: checked and not used, as on the CMM2.
 *   - the offsets are the first column and row of the image to draw.
 */
static MmResult cmd_load_bmp(const char *p) {
    getargs(&p, 11, DELIM_COMMA);
    if (argc < 1 || argc % 2 == 0) return kArgumentCount;

    char *filename = GetTempStrMemory();
    ON_FAILURE_RETURN(parse_filename(argv[0], filename, STRINGSIZE));

    const int x = has_arg(2) ? getinteger(argv[2]) : 0;
    const int y = load_top(has_arg(4) ? argv[4] : NULL);

    if (has_arg(6)) (void) getint(argv[6], -1, 7);
    const int x_offset = has_arg(8) ? getint(argv[8], 0, 3839) : 0;
    const int y_offset = has_arg(10) ? getint(argv[10], 0, 2159) : 0;

    const MmResult result = image_load_bmp_part(graphics_current, filename, x, y, x_offset, y_offset);
    if (FAILED(result)) perform_background_tasks();  // a break, now that the file is closed
    return result;
}

/** LOAD DATA file$, address: the file's bytes written to memory from address on, as on the PicoMite. */
static MmResult cmd_load_data(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 3) return kArgumentCount;
    char *filename = GetTempStrMemory();
    ON_FAILURE_RETURN(parse_filename(argv[0], filename, STRINGSIZE));
    uintptr_t to = get_poke_addr(argv[2]);
    FILE *f = fopen(filename, "rb");
    if (!f) return errno;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        memory_write(to, buf, n);
        to += n;
    }
    fclose(f);
    return kOk;
}

// Reads a font from a file that is laid out as DefineFont #8 is in a program.
// fixed in PicoMite 7bd8ef2: comments, blank lines and an indent are taken.

/** The next character of a font file, or 0 at its end. */
static int load_font_char(FILE *f) {
    const int c = fgetc(f);
    return c == EOF ? 0 : (c ? c : ' ');
}

/** Skips to the end of the line. */
static int load_font_skip_line(FILE *f, int c) {
    while (c && c != '\n') c = load_font_char(f);
    return c;
}

/** "DefineFont [#]8", the rest of its line is not looked at. */
static MmResult load_font_first_line(FILE *f, int *c) {
    for (const char *p = "DEFINEFONT"; *p; ++p, *c = load_font_char(f)) {
        if (toupper(*c) != *p) return mmresult_ex(kError, "Not a font file");
    }
    while (*c == ' ' || *c == '\t' || *c == '#') *c = load_font_char(f);
    int number = 0;
    for (; isdigit(*c) && number < 1000; *c = load_font_char(f)) number = number * 10 + *c - '0';
    if (number != FONT_LOADED) return mmresult_ex(kError, "Fonts load into #%d", FONT_LOADED);
    *c = load_font_skip_line(f, *c);
    return kOk;
}

/** The first word: the number of characters, the first of them, height and width. */
static MmResult load_font_header(uint32_t header, uint32_t **font, size_t *words) {
    const unsigned count = header >> 24, first = (header >> 16) & 0xFF;
    const unsigned bits = ((header >> 8) & 0xFF) * (header & 0xFF);
    if (first < 0x20) return mmresult_ex(kError, "Can't define non-printing characters");
    if (bits % 8 != 0) return mmresult_ex(kError, "Height x width not divisible by 8");
    *words = (count * bits / 8 + 3) / 4;
    if (*words == 0) return mmresult_ex(kError, "Not a font file");
    *font = calloc(*words + 1, sizeof(uint32_t));
    if (!*font) return kOutOfMemory;
    (*font)[0] = header;
    return kOk;
}

/** Characters that are not there are blank, words after the last one are ignored. */
static MmResult load_font_words(FILE *f, int c, uint32_t **font) {
    size_t words = 0, n = 0;
    while (c) {
        if (c <= ' ') {
            c = load_font_char(f);
            continue;
        }
        if (c == '\'') {
            c = load_font_skip_line(f, c);
            continue;
        }
        uint32_t word = 0;
        int digits = 0;
        for (; isxdigit(c); ++digits, c = load_font_char(f)) {
            word = word << 4 | (uint32_t) (isdigit(c) ? c - '0' : toupper(c) - 'A' + 10);
        }
        if (digits == 1 && word == 0xE && toupper(c) == 'N') break;  // End DefineFont
        if (digits == 0 || digits > 8 || (c > ' ' && c != '\'')) return mmresult_ex(kError, "Invalid hex word");
        if (!*font) {
            ON_FAILURE_RETURN(load_font_header(word, font, &words));
        } else if (n < words) {
            (*font)[++n] = word;
        }
    }
    return *font ? kOk : mmresult_ex(kError, "Not a font file");
}

static MmResult load_font_file(FILE *f) {
    int c = load_font_char(f);
    while (c && (c <= ' ' || c == '\'')) c = c == '\'' ? load_font_skip_line(f, c) : load_font_char(f);
    MmResult result = load_font_first_line(f, &c);
    uint32_t *font = NULL;
    if (SUCCEEDED(result)) result = load_font_words(f, c, &font);
    if (ferror(f)) result = EIO;
    if (FAILED(result)) {
        free(font);
        return result;
    }
    font_set_loaded((unsigned char *) font);
    return kOk;
}

/** LOAD FONT file$: replaces font 8 until the program ends. */
static MmResult cmd_load_font(const char *p) {
    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) return kArgumentCount;
    char *arg = GetTempStrMemory();
    char filename[STRINGSIZE];
    ON_FAILURE_RETURN(parse_filename(argv[0], arg, STRINGSIZE));
    ON_FAILURE_RETURN(path_try_extension(arg, ".fnt", filename, sizeof(filename)));
    FILE *f = fopen(filename, "r");
    if (!f) return errno;
    const MmResult result = load_font_file(f);
    fclose(f);
    return result;
}

/**
 * LOAD GIF file$ [, x] [, y]: one with several frames goes on in the background until the program
 * ends or the next LOAD GIF; without a file that is all it does.
 */
static MmResult cmd_load_gif(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    gif_stop();
    if (argc == 0) return kOk;
    if (argc % 2 == 0) return kArgumentCount;
    char *filename = GetTempStrMemory();
    ON_FAILURE_RETURN(parse_filename(argv[0], filename, STRINGSIZE));
    const int x = has_arg(2) ? getinteger(argv[2]) : 0;
    const int y = load_top(has_arg(4) ? argv[4] : NULL);
    if (!graphics_current) return kGraphicsInvalidWriteSurface;
    return gif_load(graphics_current->id, filename, x, y);
}

/** LOAD JPG file$ [, x] [, y] [, mode] [, ximage] [, yimage] */
static MmResult cmd_load_jpg(const char *p) {
    if (!graphics_current) error_throw(kGraphicsInvalidWriteSurface);

	getargs(&p, 13, DELIM_COMMA);
    if (argc < 1 || argc > 13 || (argc % 2 == 0)) return kArgumentCount;

    char *filename = GetTempStrMemory();
    ON_FAILURE_RETURN(parse_filename(argv[0], filename, STRINGSIZE));

    const int x = has_arg(2) ? getinteger(argv[2]) : 0;
    const int y = load_top(has_arg(4) ? argv[4] : NULL);
    const int mode = has_arg(6) ? getinteger(argv[6]) : -1;
    if (mode < -1 || mode > 7) {
        return mmresult_ex(kInvalidArgument, "Invalid mode: %d; valid modes are -1 to 7", mode);
    }
    const int ximage = has_arg(8) ? getinteger(argv[8]) : 0;
    const int yimage = has_arg(10) ? getinteger(argv[10]) : 0;
    const int scale = has_arg(12) ? getinteger(argv[12]) : 1;

    return image_load_jpg(graphics_current, filename, x, y, (ImageDitherMode) mode, ximage, yimage,
                          scale);
}

/**
 * LOAD PNG file$ [, x] [, y] [, t] [, cutoff] [, xoffset] [, yoffset]
 *
 * The PicoMite draws a pixel whose alpha is cutoff (20) or less in colour t of its 16 (0), or with t -1 not at all.
 * The CMM2 leaves out what has less alpha than cutoff or t * 16, nothing with t 0, and its 12-bit pages keep the alpha.
 */
static MmResult cmd_load_png(const char *p) {
    if (!graphics_current) error_throw(kGraphicsInvalidWriteSurface);

    getargs(&p, 13, DELIM_COMMA);
    if (argc == 0) return kArgumentCount;

    char *filename = GetTempStrMemory();
    ON_FAILURE_RETURN(parse_filename(argv[0], filename, STRINGSIZE));

    const int x = has_arg(2) ? getinteger(argv[2]) : 0;
    const int y = load_top(has_arg(4) ? argv[4] : NULL);
    ImagePngOptions options = { .cutoff = -1, .transparent = -1 };
    if (mmb_features.has_cmd_page) {
        const int t = has_arg(6) ? getint(argv[6], 0, 15) : 0;
        if (t) options.cutoff = t * 16 - 1;
        if (has_arg(8)) options.cutoff = (getint(argv[8], 1, 254) & 0xF0) - 1;
        options.keep_alpha = graphics_colour_depth == 12;
    } else {
        const int t = has_arg(6) ? getint(argv[6], -1, 15) : 0;
        if (t != -1) options.transparent = GRAPHICS_RGB121_COLOURS[t] & 0xFFFFFF;
        options.cutoff = has_arg(8) ? getint(argv[8], 1, 254) : 20;
    }
    options.x_offset = has_arg(10) ? getint(argv[10], 0, INT32_MAX) : 0;
    options.y_offset = has_arg(12) ? getint(argv[12], 0, INT32_MAX) : 0;

    return image_load_png(graphics_current, filename, x, y, &options);
}

/**
 * LOAD file$ [,C] [,R], as on the PicoMite. R runs the program at once and is
 * the only form allowed in a program, which chains to the other one. C, which
 * removes comments, blank lines and spaces, is what the loader always does here.
 */
static MmResult cmd_load_default(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 1 && argc != 3 && argc != 5) return kArgumentCount;
    bool run = false;
    for (int i = 2; i < argc; i += 2) {
        if (checkstring(argv[i], "R")) {
            run = true;
        } else if (!checkstring(argv[i], "C")) {
            return kSyntax;
        }
    }
    if (!run && CurrentLinePtr) return mmresult_ex(kError, "Invalid in a program");

    char *filename = GetTempStrMemory();
    ON_FAILURE_RETURN(parse_filename(argv[0], filename, STRINGSIZE));
    if (!run) return program_load_file(filename);

    // As RUN file$ would.
    static char run_args[STRINGSIZE + 2];
    snprintf(run_args, sizeof(run_args), "\"%s\"", filename);
    cmdline = run_args;
    cmd_run();
    return kOk;
}

void cmd_load(void) {
    MmResult result = kOk;
    const char *p;
    if ((p = checkstring(cmdline, "BMP"))) {
        result = cmd_load_bmp(p);
    } else if ((p = checkstring(cmdline, "DATA"))) {
        result = cmd_load_data(p);
    } else if ((p = checkstring(cmdline, "IMAGE"))) {
        result = cmd_load_bmp(p);
    } else if ((p = checkstring(cmdline, "JPG"))) {
        result = cmd_load_jpg(p);
    } else if ((p = checkstring(cmdline, "GIF"))) {
        result = cmd_load_gif(p);
    } else if ((p = checkstring(cmdline, "FONT"))) {
        result = cmd_load_font(p);
    } else if ((p = checkstring(cmdline, "PNG"))) {
        result = cmd_load_png(p);
    } else if ((p = checkstring(cmdline, "CONTEXT"))) {
        // LOAD CONTEXT [KEEP], as in version 8; KEEP leaves it for another time.
        const bool keep = checkstring(p, "KEEP") != NULL;
        if (!keep && !parse_is_end(p)) ERROR_SYNTAX;
        thread_none();
        for (int i = 0; i < varcnt; i++) {
            if (vartbl[i].type != T_NOTYPE && vartbl[i].level == 0) erase_in_function(i);
        }
        ON_FAILURE_ERROR(context_restore(mmb_saved_context));
        if (!keep) context_free(&mmb_saved_context);
    } else {
        thread_main_only();
        result = cmd_load_default(cmdline);
    }
    ON_FAILURE_ERROR(result);
}
