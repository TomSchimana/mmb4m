/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_kill.c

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

#include <ctype.h>
#include <string.h>

#include "../common/mmb4l.h"
#include "../common/display.h"
#include "../common/error.h"
#include "../common/file.h"
#include "../common/file_match.h"
#include "../common/keybuf.h"
#include "../common/parse.h"
#include "../common/prompt.h"

/** Waits for Y or N at the prompt, shows it, and says whether it was Y. */
static bool kill_confirmed(void) {
    ON_FAILURE_ERROR_EX(display_flush(), false);
    int ch = -1;
    do {
        ON_FAILURE_ERROR_EX(prompt_getc(&ch), false);
        ch = ch == '\r' && keybuf_exhausted() ? 'N' : toupper(ch);  // the input has ended
    } while (ch != 'Y' && ch != 'N');
    display_puts(ch == 'Y' ? "Y\r\n" : "N\r\n");
    return ch == 'Y';
}

/** KILL "*.txt" [, ALL], as in version 8: at the prompt only, asked file by file, or once with ALL. */
static void kill_matching(const char *fspec, bool all) {
    if (CurrentLinePtr) ERROR_INVALID_IN_PROGRAM;
    char dir[PATH_MAX];
    const char *name = file_match_names(fspec, dir, sizeof(dir));
    if (all) {
        display_puts("Deleting ");
        display_puts(fspec);
        display_puts("\r\nAre you sure ? (Y/N) ");
        if (!kill_confirmed()) return;
    }
    for (; *name; name += strlen(name) + 1) {
        display_puts("Deleting ");
        display_puts(name);
        if (all) {
            display_puts("\r\n");
        } else {
            display_puts(" ? (Y/N) ");
            if (!kill_confirmed()) continue;
        }
        char path[PATH_MAX];
        if (snprintf(path, sizeof(path), "%s%s", dir, name) >= (int) sizeof(path)) {
            ON_FAILURE_ERROR(kFilenameTooLong);
        }
        ON_FAILURE_ERROR(file_delete(path));
    }
}

void cmd_kill(void) {
    getargs(&cmdline, 3, DELIM_COMMA);
    const bool all = argc == 3 && checkstring(argv[2], "ALL");
    if (argc != 1 && !all) ERROR_SYNTAX;
    char *filename = GetTempStrMemory();
    ON_FAILURE_ERROR(parse_filename(argv[0], filename, STRINGSIZE));
    if (file_match_is_wildcard(filename)) {
        kill_matching(filename, all);
    } else {
        ON_FAILURE_ERROR(file_delete(filename));
    }
}
