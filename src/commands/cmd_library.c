/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_library.c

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

// LIBRARY, as in version 8. The boards keep the library as tokens in flash;
// here it is the file library.bas in MMBasic's own directory, which the loader
// reads behind every program (program.c).

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../common/cstring.h"
#include "../common/display.h"
#include "../common/error.h"
#include "../common/file.h"
#include "../common/keybuf.h"
#include "../common/mmb4l.h"
#include "../common/path.h"
#include "../common/program.h"
#include "../common/prompt.h"
#include "../core/Commands.h"
#include "../core/thread.h"

void cmd_run_again(void);

/** END LIBRARY, which the loader puts behind the library: its own statements have run, now the program's. */
void cmd_end_library(void) {
    if (!program_library_start) ERROR_SYNTAX;
    nextstmt = ProgMemory;
}

static void library_path(char *path) {
    ON_FAILURE_ERROR(program_library_path(path, PATH_MAX));
}

/** Reads a whole text file into malloc()ed memory, each file ending with a new line; NULL if there is none. */
char *program_read_text(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t size = 0, capacity = 4096;
    char *text = (char *) malloc(capacity);
    while (text) {
        size += fread(text + size, 1, capacity - size - 2, f);
        if (size < capacity - 2) break;
        capacity *= 2;
        char *grown = (char *) realloc(text, capacity);
        if (!grown) free(text);
        text = grown;
    }
    if (ferror(f)) {  // a directory
        free(text);
        text = NULL;
    }
    fclose(f);
    if (!text) return NULL;
    if (size > 0 && text[size - 1] != '\n') text[size++] = '\n';
    text[size] = '\0';
    return text;
}

/** Writes library.bas, by way of another file so that a failure leaves the old one. */
static MmResult library_write(const char *text) {
    char path[PATH_MAX], new_path[PATH_MAX];
    ON_FAILURE_RETURN(file_get_config_dir(path, sizeof(path)));
    ON_FAILURE_RETURN(path_mkdir(path));
    ON_FAILURE_RETURN(program_library_path(path, sizeof(path)));
    if (snprintf(new_path, sizeof(new_path), "%s.new", path) >= (int) sizeof(new_path)) return kFilenameTooLong;
    errno = 0;
    FILE *f = fopen(new_path, "wb");
    if (!f) return errno;
    bool ok = fputs(text, f) >= 0;
    ok = (fclose(f) == 0) && ok;
    if (ok && rename(new_path, path) == 0) return kOk;
    const MmResult result = errno ? errno : kError;
    (void) remove(new_path);
    return result;
}

/** Adds the program in memory to 'text', malloc()ed or NULL, one line after the other; NULL if there is no memory. */
char *program_add_text(char *text) {
    size_t size = text ? strlen(text) : 0;
    char b[STRINGSIZE * 2];
    for (const char *q = ProgMemory; !(q[0] == 0 && q[1] == 0) && q != program_library_start; ) {
        if (*q != T_NEWLINE) {
            q++;
            continue;
        }
        q = llist(b, q);
        // A line of the program ends in the loader's note of where it is
        // from; the two the loader adds, the path and the END, have none.
        char *mark = NULL;
        for (char *m = strstr(b, "'|"); m; m = strstr(m + 1, "'|")) mark = m;
        if (!mark) continue;
        *mark = '\0';
        const size_t len = strlen(b);
        char *grown = (char *) realloc(text, size + len + 2);
        if (!grown) {
            free(text);
            return NULL;
        }
        text = grown;
        memcpy(text + size, b, len);
        size += len;
        text[size++] = '\n';
        text[size] = '\0';
    }
    return text;
}

/** LIBRARY SAVE: the program in memory is added to the library, and is then gone. */
static void library_save(void) {
    if (CurrentLinePtr) ERROR_INVALID_IN_PROGRAM;
    if (*ProgMemory != T_NEWLINE) error_throw_ex(kError, "Nothing to save");
    char path[PATH_MAX];
    library_path(path);
    char *text = program_add_text(program_read_text(path));
    const size_t size = text ? strlen(text) : 0;
    const MmResult result = text ? library_write(text) : kError;
    free(text);
    ON_FAILURE_ERROR(result);
    char buf[64];
    snprintf(buf, sizeof(buf), "Library Saved %d bytes\r\n", (int) size);
    display_puts(buf);
    memset(ProgMemory, 0, 3);
    program_library_start = NULL;
    CurrentFile[0] = '\0';
    ON_FAILURE_ERROR(ClearRuntime());
    longjmp(mark, JMP_NEW);
}

static void library_list(const char *p, bool all) {
    int fnbr = 0;
    if (all) p = list_redirect(p, &fnbr);
    if (!all && CurrentLinePtr) ERROR_INVALID_IN_PROGRAM;
    if (!parse_is_end(p)) ERROR_SYNTAX;
    list_redirect_begin(fnbr);
    int count = program_library_start ? program_library_ram_count : 0;
    int list_count = 1;
    for (int i = 0; i < (count ? count : 1); i++) {
        char path[PATH_MAX];
        if (count) strcpy(path, program_library_ram[i]);
        else library_path(path);
        char *text = program_read_text(path);
        if (!text) break;
        char *copy = (char *) GetTempMemory(strlen(text) + 1);  // a break in the list must not lose it
        strcpy(copy, text);
        free(text);
        for (char *line = strtok(copy, "\n"); line; line = strtok(NULL, "\n")) {
            const size_t len = strlen(line);
            if (len && line[len - 1] == '\r') line[len - 1] = '\0';
            display_puts(line);
            ListNewLine(&list_count, all);
        }
    }
    list_redirect_end();
}

static void library_delete(void) {
    if (CurrentLinePtr) ERROR_INVALID_IN_PROGRAM;
    char path[PATH_MAX];
    library_path(path);
    if (remove(path) != 0 && errno != ENOENT) ON_FAILURE_ERROR(errno);
}

static void library_disk(const char *p, bool load) {
    if (CurrentLinePtr) ERROR_INVALID_IN_PROGRAM;
    char *filename = GetTempStrMemory(), path[PATH_MAX];
    ON_FAILURE_ERROR(parse_filename(p, filename, STRINGSIZE));
    library_path(path);
    char *text = program_read_text(load ? filename : path);
    if (!text) {
        if (load) ON_FAILURE_ERROR(kFileNotFound);
        error_throw_ex(kError, "No library to store");
    }
    MmResult result = kOk;
    if (load) {
        result = library_write(text);
    } else {
        errno = 0;
        FILE *f = fopen(filename, "wb");
        if (!f || fputs(text, f) < 0) result = errno ? errno : kError;
        if (f && fclose(f) != 0 && SUCCEEDED(result)) result = errno;
    }
    free(text);
    ON_FAILURE_ERROR(result);
}

/** Is the running statement the first of the program ? */
static bool library_is_first_statement(void) {
    const char *p = ProgMemory + 1;  // The loader's line with the program's path is in front of it.
    skipline(p);
    if (CurrentLinePtr != p) return false;
    // Not the second one of that line.
    for (p++; *p == ' ' || *p == T_LINENBR || *p == T_LABEL; ) {
        p += *p == T_LINENBR ? 3 : *p == T_LABEL ? p[1] + 2 : 1;
    }
    return cmdline >= p && cmdline <= p + strlen(p);
}

/**
 * LIBRARY LOAD file$ [, file$ ...] [, O] [, RAM]: the program brings its own
 * library. It starts again behind it, and this statement then does nothing.
 */
static void library_load(const char *p) {
    getargs(&p, 2 * (MAX_LIBRARY_FILES + 2) - 1, DELIM_COMMA);
    if (!(argc & 1)) ERROR_SYNTAX;
    char (*files)[STRINGSIZE] = (char (*)[STRINGSIZE]) GetTempMemory(MAX_LIBRARY_FILES * STRINGSIZE);
    int count = 0;
    bool overwrite = false, ram = false;
    for (int i = 0; i < argc; i += 2) {
        if (checkstring(argv[i], "O") || checkstring(argv[i], "OVERWRITE")) {
            overwrite = true;
        } else if (checkstring(argv[i], "RAM")) {
            ram = true;
        } else {
            if (count == MAX_LIBRARY_FILES) error_throw_ex(kError, "No more than % files", MAX_LIBRARY_FILES);
            char name[STRINGSIZE];
            ON_FAILURE_ERROR(parse_filename(argv[i], name, STRINGSIZE));
            ON_FAILURE_ERROR(path_get_canonical(name, files[count], STRINGSIZE));
            if (!path_exists(files[count])) {
                ON_FAILURE_ERROR(mmresult_ex(kFileNotFound, "File not found: %s", files[count]));
            }
            count++;
        }
    }
    if (count == 0) ERROR_SYNTAX;

    if (ram) {
        bool same = program_library_ram_count == count;
        for (int i = 0; same && i < count; i++) same = strcmp(files[i], program_library_ram[i]) == 0;
        if (same) return;
    }

    char *text = NULL;
    if (!ram) {
        size_t size = 0;
        for (int i = 0; i < count; i++) {
            char *more = program_read_text(files[i]);
            char *grown = more ? (char *) realloc(text, size + strlen(more) + 1) : NULL;
            if (!grown) {
                free(text);
                free(more);
                ON_FAILURE_ERROR(mmresult_ex(kError, "Cannot read %s", files[i]));
            }
            text = grown;
            strcpy(text + size, more);
            size += strlen(more);
            free(more);
        }
        char path[PATH_MAX];
        library_path(path);
        char *old = program_read_text(path);
        const bool same = old && strcmp(old, text) == 0;
        const bool other = old && *old;
        free(old);
        if (same) {
            free(text);
            return;
        }
        if (CurrentLinePtr && !library_is_first_statement()) {
            free(text);
            error_throw_ex(kError, "Must be the first statement in the program");
        }
        if (other && !overwrite) {
            display_puts("\r\nThis replaces the library that is there - are you sure (Y/N) ? ");
            display_flush();
            int ch = -1;
            do {
                if (FAILED(prompt_getc(&ch)) || (ch == '\r' && keybuf_exhausted())) ch = 'N';
                ch = toupper(ch);
            } while (ch != 'Y' && ch != 'N');
            display_puts(ch == 'Y' ? "Y\r\n" : "N\r\n");
            if (ch == 'N') {
                free(text);
                error_throw_ex(kError, "Library not replaced");
            }
        }
        const MmResult result = library_write(text);
        free(text);
        ON_FAILURE_ERROR(result);
        if (CurrentLinePtr) cmd_run_again();
        return;
    }

    if (!CurrentLinePtr) ERROR_INVALID("at the prompt");
    if (!library_is_first_statement()) error_throw_ex(kError, "Must be the first statement in the program");
    program_library_ram_count = count;
    for (int i = 0; i < count; i++) strcpy(program_library_ram[i], files[i]);
    program_library_keep = true;
    cmd_run_again();
}

void cmd_library(void) {
    thread_main_only();
    const char *p;
    if ((p = checkstring(cmdline, "LOAD"))) library_load(p);
    else if (checkstring(cmdline, "SAVE")) library_save();
    else if (checkstring(cmdline, "DELETE")) library_delete();
    else if ((p = checkstring(cmdline, "LIST ALL"))) library_list(p, true);
    else if ((p = checkstring(cmdline, "LIST"))) library_list(p, false);
    else if ((p = checkstring(cmdline, "DISK SAVE"))) library_disk(p, false);
    else if ((p = checkstring(cmdline, "DISK LOAD"))) library_disk(p, true);
    else ERROR_SYNTAX;
}
