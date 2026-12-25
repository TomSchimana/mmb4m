/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_help.c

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

#include <SDL.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "../common/console.h"
#include "../common/cstring.h"
#include "../common/display.h"
#include "../common/error.h"
#include "../common/file.h"
#include "../common/mmb4l.h"
#include "../common/utility.h"
#include "../core/Commands.h"
#include "../core/tokentbl.h"

#define HELP_FILE  "help.txt"

/** What follows HELP: a string expression when it starts with a quote, else the words as typed. */
static const char *help_name(const char *p) {
    skipspace(p);
    if (*p == '"') return getCstring(p);
    char *name = GetTempStrMemory();
    size_t n = 0;
    // A comment ends the name; the loader's line note is one without a blank before it.
    while (*p && !(*p == '\'' && (p[1] == '|' || (n > 0 && name[n - 1] == ' ')))) {
        char word[2] = { *p, 0 };
        const char *text = word;
        if ((unsigned char) *p >= C_BASETOKEN) {
            const FunctionToken token = tokentbl_read(&p);  // tokenname() is a macro
            text = tokenname(token);                        // a function or operator, tokenised
        } else {
            p++;
        }
        while (*text && n < STRINGSIZE - 1) name[n++] = *text++;
    }
    while (n > 0 && name[n - 1] == ' ') n--;
    name[n] = 0;
    return name;
}

/** help.txt of the user's own, in MMBasic's directory, else the one beside the program. */
static FILE *help_open(void) {
    char path[PATH_MAX];
    if (SUCCEEDED(file_get_config_dir(path, sizeof(path)))
            && SUCCEEDED(file_append_path(path, HELP_FILE, sizeof(path)))) {
        FILE *f = fopen(path, "rb");
        if (f) return f;
    }
    FILE *f = NULL;
    char *base = SDL_GetBasePath();  // ends in the path separator
    if (base) {
        if (SUCCEEDED(cstring_cpy(path, base, sizeof(path)))
                && SUCCEEDED(cstring_cat(path, HELP_FILE, sizeof(path)))) f = fopen(path, "rb");
        SDL_free(base);
    }
    return f;
}

/** Is 'topic' the name asked for, * standing for any characters and ? for one, in either case? */
static bool help_matches(const char *pattern, const char *topic) {
    const char *star = NULL, *resume = NULL;
    while (*topic) {
        if (*pattern == '*') {
            star = ++pattern;
            resume = topic;
        } else if (*pattern == '?' || toupper((unsigned char) *pattern) == toupper((unsigned char) *topic)) {
            pattern++;
            topic++;
        } else if (star) {
            pattern = star;
            topic = ++resume;
        } else {
            return false;
        }
    }
    while (*pattern == '*') pattern++;
    return !*pattern;
}

/** One line of a topic, broken at spaces to the width, paged as LIST pages. */
static void help_print(const char *text, int width, int *count) {
    size_t length = strlen(text);
    do {
        size_t n = length;
        size_t skip = 0;
        if (n > (size_t) width) {
            n = width;
            while (n > 0 && text[n] != ' ') n--;
            skip = n ? 1 : 0;
            if (!n) n = width;
        }
        for (size_t i = 0; i < n; ++i) (void) display_putc(text[i]);
        ON_FAILURE_ERROR(display_flush());
        ListNewLine(count, false);
        text += n + skip;
        length -= n + skip;
    } while (length);
}

/**
 * HELP [name]
 *   - the topics of help.txt whose names match, as in version 8: a topic is a line "~NAME" and
 *     the lines after it, up to the next one.
 */
void cmd_help(void) {
    const char *name = help_name(cmdline);
    if (!*name) {
        display_puts("Enter help and the name of the command or function\r\n"
                     "Use * for multicharacter wildcard or ? for single character wildcard\r\n");
        ON_FAILURE_ERROR(display_flush());
        return;
    }

    int width = 0, height = 0;
    ON_FAILURE_ERROR(display_get_size(false, &width, &height));
    width = width > 2 ? width - 1 : 79;

    // Ctrl-C at the pager leaves by a jump: the file is closed by the next HELP.
    static FILE *f = NULL;
    if (f) fclose(f);
    f = help_open();
    if (!f) error_throw_ex(kError, "help.txt not found");

    char line[STRINGSIZE * 2];
    bool printing = false;
    int count = 1;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] == '~') {
            if (printing) ListNewLine(&count, false);
            printing = help_matches(name, line + 1);
        } else if (printing) {
            help_print(line, width, &count);
        }
    }
    fclose(f);
    f = NULL;
}
