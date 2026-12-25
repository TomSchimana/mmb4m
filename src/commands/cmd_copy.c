/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_copy.c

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

#include "../common/display.h"
#include "../common/error.h"
#include "../common/file.h"
#include "../common/file_match.h"
#include "../common/mmb4l.h"
#include "../common/streamio.h"
#include "../common/utility.h"
#include "../core/tokentbl.h"

#include <sys/stat.h>

static void copy_file(const char *src_filename, const char *dst_filename) {
    // fixed in PicoMite ee680d4
    // Opening the destination with "w" empties it, so a copy onto the source
    // itself, under any name or through a link, would leave an empty file.
    struct stat src_stat, dst_stat;
    if (stat(src_filename, &src_stat) == 0 && stat(dst_filename, &dst_stat) == 0
            && src_stat.st_dev == dst_stat.st_dev && src_stat.st_ino == dst_stat.st_ino) {
        error_throw_ex(kError, "Source and destination are the same");
    }

    // fixed in PicoMite 6aa8870
    // A folder opens for reading but cannot be read: stop before opening the
    // destination with "w" empties it.
    if (stat(src_filename, &src_stat) == 0 && S_ISDIR(src_stat.st_mode)) ON_FAILURE_ERROR(EISDIR);

    const int src_fnbr = streamio_find_free();
    ON_FAILURE_ERROR(streamio_open(src_filename, "r", src_fnbr));

    const int dst_fnbr = streamio_find_free();
    MmResult result = streamio_open(dst_filename, "w", dst_fnbr);  // We'll just overwrite any existing file
    if (FAILED(result)) {
        (void) streamio_close(src_fnbr);
        ON_FAILURE_ERROR(result);
    }

    char c;
    while (1) {
        if (streamio_eof(src_fnbr)) break;
        c = streamio_getc(src_fnbr);
        streamio_putc(dst_fnbr, c);
    }

    result = streamio_close(src_fnbr);
    if (FAILED(result)) {
        (void) streamio_close(dst_fnbr);
        ON_FAILURE_ERROR(result);
    }
    ON_FAILURE_ERROR(streamio_close(dst_fnbr));
}

/** COPY "*.txt" TO dir$, as in version 8: at the prompt only, each file named as it is copied. */
static void copy_matching(const char *fspec, const char *to) {
    if (CurrentLinePtr) ERROR_INVALID_IN_PROGRAM;
    if (!file_exists_dir(to)) error_throw_ex(kError, "$ not a directory", to);
    char dir[PATH_MAX];
    const char *name = file_match_names(fspec, dir, sizeof(dir));
    const char *slash = to[strlen(to) - 1] == '/' ? "" : "/";
    for (; *name; name += strlen(name) + 1) {
        display_puts("Copying ");
        display_puts(name);
        display_puts("\r\n");
        char src[PATH_MAX], dst[PATH_MAX];
        if (snprintf(src, sizeof(src), "%s%s", dir, name) >= (int) sizeof(src)
                || snprintf(dst, sizeof(dst), "%s%s%s", to, slash, name) >= (int) sizeof(dst)) {
            ON_FAILURE_ERROR(kFilenameTooLong);
        }
        copy_file(src, dst);
    }
}

/** @param  other_drive  The same name on the other drive is no copy of a file onto itself: it is there already. */
static void copy_drives(const char *p, bool other_drive) {
    const DelimType delim[] = { tokenTO, ',', 0 };
    getargs(&p, 3, delim);
    if (argc != 3) ON_FAILURE_ERROR(kArgumentCount);
    char *from = GetTempStrMemory();
    ON_FAILURE_ERROR(parse_filename(argv[0], from, STRINGSIZE));
    char *to = GetTempStrMemory();
    ON_FAILURE_ERROR(parse_filename(argv[2], to, STRINGSIZE));
    if (other_drive && strcmp(from, to) == 0 && file_exists_regular(from)) return;
    copy_file(from, to);
}

void cmd_copy(void) {
    // COPY A2B from$ TO to$ and the like: between the PicoMite's drives, which are one here.
    static const char *const drives[] = { "A2A", "A2B", "B2A", "B2B", NULL };
    for (int i = 0; drives[i]; i++) {
        const char *p = checkstring(cmdline, drives[i]);
        if (p) {
            copy_drives(p, i == 1 || i == 2);
            return;
        }
    }

    const DelimType delim[] = { tokenTO, 0 };
    getargs(&cmdline, 3, delim);
    if (argc != 3) ON_FAILURE_ERROR(kArgumentCount);

    char *src_filename = GetTempStrMemory();
    ON_FAILURE_ERROR(parse_filename(argv[0], src_filename, STRINGSIZE));
    char *dst_filename = GetTempStrMemory();
    ON_FAILURE_ERROR(parse_filename(argv[2], dst_filename, STRINGSIZE));

    if (file_match_is_wildcard(src_filename)) {
        copy_matching(src_filename, dst_filename);
        return;
    }

    // Into a directory: the copy keeps the file's name.
    char path[PATH_MAX];
    if (file_exists_dir(dst_filename)) {
        const char *name = strrchr(src_filename, '/');
        name = name ? name + 1 : src_filename;
        const char *slash = dst_filename[strlen(dst_filename) - 1] == '/' ? "" : "/";
        if (snprintf(path, sizeof(path), "%s%s%s", dst_filename, slash, name) >= (int) sizeof(path)) {
            ON_FAILURE_ERROR(kFilenameTooLong);
        }
        dst_filename = path;
    }
    copy_file(src_filename, dst_filename);
}
