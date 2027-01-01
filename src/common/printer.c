/*-*****************************************************************************

MMBasic for Linux (MMB4L)

printer.c

Copyright 2021-2025 Geoff Graham, Peter Mather and Thomas Hugo Williams.
Copyright 2026 Thomas Schimana.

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

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "mmb4l.h"
#include "cstring.h"
#include "file.h"
#include "file_private.h"
#include "path.h"
#include "printer.h"
#include "program.h"
#include "streamio.h"
#include "system.h"

#if defined(_WIN32)
#define popen _popen
#define pclose _pclose
#endif

static char printer_options[STRINGSIZE];
static char printer_title[STRINGSIZE];  // what LIST ALL listed first, or ""

bool printer_is_name(const char *name) {
    return cstring_ncasecmp(name, "LPT1:", 5) == 0;
}

/** A text file of its own for each job. */
static MmResult printer_new_path(char *path, size_t sz) {
    char dir[PATH_MAX];
    ON_FAILURE_RETURN(file_get_config_dir(dir, sizeof(dir)));
    ON_FAILURE_RETURN(path_mkdir(dir));
    int n = 0;
    do {
        char name[48];
        snprintf(name, sizeof(name), "printout-%d-%d.txt", system_getpid(), ++n);
        ON_FAILURE_RETURN(cstring_cpy(path, dir, sz));
        ON_FAILURE_RETURN(file_append_path(path, name, sz));
    } while (path_exists(path));
    return kOk;
}

/** Runs a command, keeps the start of what it says and returns whether it went well. */
static bool printer_run(const char *command, char *said, size_t sz) {
    said[0] = '\0';
    FILE *f = popen(command, "r");
    if (!f) return false;
    size_t len = 0;
    for (;;) {
        const int ch = fgetc(f);
        if (ch == EOF) {
            if (!ferror(f) || errno != EINTR) break;
            clearerr(f);  // the window was resized
            continue;
        }
        if (len + 1 < sz) said[len++] = ch < ' ' ? ' ' : (char) ch;
    }
    while (len > 0 && said[len - 1] == ' ') len--;
    said[len] = '\0';
    return pclose(f) == 0;
}

/** Appends an argument in the shell's single quotes. */
static MmResult printer_cat_quoted(char *command, const char *arg, size_t sz) {
    ON_FAILURE_RETURN(cstring_cat(command, " '", sz));
    for (; *arg; arg++) {
        const char one[2] = { *arg, '\0' };
        ON_FAILURE_RETURN(cstring_cat(command, *arg == '\'' ? "'\\''" : one, sz));
    }
    return cstring_cat(command, "'", sz);
}

MmResult printer_open(const char *name, int fnbr) {
    if (streamio_printer_fnbr) return mmresult_ex(kError, "LPT1: is already open");
    char said[STRINGSIZE];
    // Now, and not after the program has written it all.
    if (!printer_run("command -v lp", said, sizeof(said))) {
        return mmresult_ex(kError, "LPT1: needs the program lp");
    }
    char path[PATH_MAX];
    ON_FAILURE_RETURN(printer_new_path(path, sizeof(path)));
    ON_FAILURE_RETURN(streamio_open(path, "wb", fnbr));
    ON_FAILURE_RETURN(cstring_cpy(streamio_printer_path, path, sizeof(streamio_printer_path)));
    ON_FAILURE_RETURN(cstring_cpy(printer_options, name + 5, sizeof(printer_options)));
    printer_title[0] = '\0';
    streamio_printer_fnbr = fnbr;
    return kOk;
}

// fixed in PicoMite 91f6068
void printer_listed(int fnbr, const char *filename) {
    if (fnbr != streamio_printer_fnbr || printer_title[0]) return;
    const char *name = strrchr(filename, '/');
    snprintf(printer_title, sizeof(printer_title), "%s", name ? name + 1 : filename);
}

static MmResult printer_print(FILE *text, const char *path) {
    if (fflush(text) != 0 || ferror(text)) {
        return mmresult_ex(kError, "Not printed, the text is not complete in %s", path);
    }
    if (path_is_empty(path)) return kOk;

    const char *title = strrchr(CurrentFile, '/');
    title = *printer_title ? printer_title : title ? title + 1 : CurrentFile;
    char command[2 * PATH_MAX] = "lp -t";
    ON_FAILURE_RETURN(printer_cat_quoted(command, *title ? title : "MMBasic", sizeof(command)));
    ON_FAILURE_RETURN(cstring_cat(command, " ", sizeof(command)));
    ON_FAILURE_RETURN(cstring_cat(command, printer_options, sizeof(command)));
    ON_FAILURE_RETURN(printer_cat_quoted(command, path, sizeof(command)));
    ON_FAILURE_RETURN(cstring_cat(command, " 2>&1 </dev/null", sizeof(command)));

    char said[STRINGSIZE];
    if (!printer_run(command, said, sizeof(said))) {
        return mmresult_ex(kError, "Not printed, the text is in %s: %s", path, said);
    }
    return kOk;
}

MmResult printer_close(void) {
    const int fnbr = streamio_printer_fnbr;
    const MmResult result = printer_print(file_table[fnbr].file_ptr, streamio_printer_path);
    if (FAILED(result)) streamio_printer_fnbr = 0;  // the text is kept
    (void) streamio_close(fnbr);
    return result;
}
