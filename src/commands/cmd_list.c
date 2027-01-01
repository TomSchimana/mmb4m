/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_list.c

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

#include <errno.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "../common/cstring.h"
#include "../common/display.h"
#include "../common/error.h"
#include "../common/hash.h"
#include "../common/keycodes.h"
#include "../common/logger.h"
#include "../common/mmb4l.h"
#include "../common/mmgetline.h"
#include "../common/parse.h"
#include "../common/printer.h"
#include "../common/program.h"
#include "../common/streamio.h"
#include "../common/utility.h"
#include "../core/Commands.h"
#include "../core/structs.h"
#include "../core/tokentbl.h"
#include "../core/thread.h"

#define ERROR_NOTHING_TO_LIST  error_throw_ex(kError, "Nothing to list")

void cmd_files_internal(const char *);      // cmd_files.c
MmResult cmd_graphics_list(const char *p);  // cmd_graphics.c
void cmd_option_list(const char *);         // cmd_option.c

static void ListProgram(const char *p, int all) {
    int width = -1, height = -1;
    ON_FAILURE_ERROR(display_get_size(false, &width, &height));
    int x = -1, y = -1;
    ON_FAILURE_ERROR(display_get_cursor_pos(false, &x, &y));

    char b[TKNBUF_SIZE];
    char *pp;
    int ListCnt = 1;

    while(!(*p == 0 || *p == 0xff) && p != program_library_start) {                               // normally a LIST ends at the break so this is a safety precaution
        if(*p == T_NEWLINE) {
            p = llist(b, p);                                        // otherwise expand the line
            pp = b;
            while(*pp) {
                if (x >= width) ListNewLine(&ListCnt, all);
                (void) display_putc(*pp++);
            }
            ON_FAILURE_ERROR(display_flush());
            ListNewLine(&ListCnt, all);
            if(p[0] == 0 && p[1] == 0) break;                       // end of the listing ?
        }
    }
}

/**
 * LIST PROFILE, as on the Colour Maximite 2: each line of the program with the
 * times it ran and the average microseconds it took, from OPTION PROFILING ON.
 */
static MmResult cmd_list_profile(const char *p) {
    if (!parse_is_end(p)) return kUnexpectedText;
    if (CurrentLinePtr) return mmresult_ex(kError, "Invalid in a program");
    const char *q = ProgMemory;
    uint32_t count;
    int64_t ns;
    if (*q != T_NEWLINE || !profile_line_stats(q, &count, &ns)) {
        return mmresult_ex(kError, "Profiling not enabled");
    }
    char b[TKNBUF_SIZE];
    char buf[64];
    int ListCnt = 1;
    while (!(*q == 0 || *q == 0xff) && q != program_library_start) {
        if (*q == T_NEWLINE) {
            (void) profile_line_stats(q, &count, &ns);
            if (count) {
                snprintf(buf, sizeof(buf), "%10u %10.1f  ", count, (double) ns / count / 1000.0);
            } else {
                snprintf(buf, sizeof(buf), "%10s %10s  ", "", "");
            }
            display_puts(buf);
            q = llist(b, q);
            // The loader's file and line note ends the line: the last "'|", as one
            // may also stand in a string constant.
            char *marker = NULL;
            for (char *m = strstr(b, "'|"); m; m = strstr(m + 1, "'|")) marker = m;
            if (marker) *marker = '\0';
            display_puts(b);
            ON_FAILURE_RETURN(display_flush());
            ListNewLine(&ListCnt, false);
            if (q[0] == 0 && q[1] == 0) break;
        } else {
            q++;
        }
    }
    return kOk;
}

static void list_variable_name(const struct s_vartbl *var, char *out, size_t out_sz);

// LIST PROFILE CSV, as on the CMM2 V8: LIST PROFILE's counts and times, with
// each line's text, file and line number, written to the program's name with
// CSV in place of its extension. Never run lines count 0.
static MmResult cmd_list_profile_csv(const char *p) {
    if (!parse_is_end(p)) return kUnexpectedText;
    const char *q = ProgMemory;
    uint32_t count;
    int64_t ns;
    if (*q != T_NEWLINE || !profile_line_stats(q, &count, &ns)) {
        return mmresult_ex(kError, "Profiling not enabled");
    }
    if (!CurrentFile[0]) return mmresult_ex(kError, "Program not saved");
    char fn[STRINGSIZE];
    if (FAILED(cstring_cpy(fn, CurrentFile, sizeof(fn)))) return kFilenameTooLong;
    const size_t len = strlen(fn);
    if (len > 4 && fn[len - 4] == '.') {
        strcpy(fn + len - 3, "CSV");
    } else if (FAILED(cstring_cat(fn, ".CSV", sizeof(fn)))) {
        return kFilenameTooLong;
    }
    if (!CurrentLinePtr) {
        display_puts("Creating ");
        display_puts(fn);
        display_puts("\r\n");
    }
    FILE *f = fopen(fn, "wb");
    if (!f) return errno;
    char b[TKNBUF_SIZE];
    q = llist(b, q);  // the loader's first line, the program's path, is not a source line
    while (!(*q == 0 || *q == 0xff)) {
        if (*q == T_NEWLINE) {
            if (!profile_line_stats(q, &count, &ns)) count = 0;
            fprintf(f, "%10u,%10.1f,  \"", count, count ? (double) ns / count / 1000.0 : 0.0);
            q = llist(b, q);
            // The loader's note ends the line: the last "'|", then the file
            // (an #INCLUDE file's only) and the line number.
            char *marker = NULL;
            for (char *m = strstr(b, "'|"); m; m = strstr(m + 1, "'|")) marker = m;
            const char *note = "";
            if (marker) {
                *marker = '\0';
                note = marker + 2;
            }
            fprintf(f, "%s\",%s%s\r\n", b, strchr(note, ',') ? "" : ",", note);
            if (q[0] == 0 && q[1] == 0) break;
        } else {
            q++;
        }
    }
    if (fclose(f) != 0) return errno;
    return kOk;
}

// True when an earlier entry of the domain in this bucket has the same name.
static bool cmd_list_collision_seen(int first, int j, bool local, int bucket) {
    for (int k = first; k < j; k++) {
        if (!vartbl[k].type || (vartbl[k].level != 0) != local) continue;
        if ((int) (hash_cstring(vartbl[k].name, MAXVARLEN) % VARS_HASHMAP_SIZE) != bucket) continue;
        if (memcmp(vartbl[k].name, vartbl[j].name, MAXVARLEN) == 0) return true;
    }
    return false;
}

// LIST COLLISIONS, as on the PicoMite and the CMM2 V8: the names that fall in
// the same slot of the variable hash table, global and local apart, each once.
static int cmd_list_collision_domain(const char *domain, bool local, int *list_cnt) {
    char line[2 * MAXVARLEN + 32];
    char name[2 * MAXVARLEN + 3];
    char *seen = GetTempMemory(VARS_HASHMAP_SIZE);
    memset(seen, 0, VARS_HASHMAP_SIZE);
    int groups = 0;
    for (int i = 0; i < varcnt; i++) {
        if (!vartbl[i].type || (vartbl[i].level != 0) != local) continue;
        const int bucket = (int) (hash_cstring(vartbl[i].name, MAXVARLEN) % VARS_HASHMAP_SIZE);
        if (seen[bucket]) continue;
        seen[bucket] = 1;
        int count = 0;
        for (int j = i; j < varcnt; j++) {
            if (!vartbl[j].type || (vartbl[j].level != 0) != local) continue;
            if ((int) (hash_cstring(vartbl[j].name, MAXVARLEN) % VARS_HASHMAP_SIZE) != bucket) continue;
            if (!cmd_list_collision_seen(i, j, local, bucket)) count++;
        }
        if (count < 2) continue;
        groups++;
        snprintf(line, sizeof(line), "%s bucket %d:", domain, bucket);
        display_puts(line);
        ListNewLine(list_cnt, false);
        for (int j = i; j < varcnt; j++) {
            if (!vartbl[j].type || (vartbl[j].level != 0) != local) continue;
            if ((int) (hash_cstring(vartbl[j].name, MAXVARLEN) % VARS_HASHMAP_SIZE) != bucket) continue;
            if (cmd_list_collision_seen(i, j, local, bucket)) continue;
            list_variable_name(&vartbl[j], name, sizeof(name));
            snprintf(line, sizeof(line), "  %s", name);
            display_puts(line);
            ListNewLine(list_cnt, false);
        }
    }
    if (groups == 0) {
        snprintf(line, sizeof(line), "%s: none", domain);
        display_puts(line);
        ListNewLine(list_cnt, false);
    }
    return groups;
}

/** LIST COLLISIONS [#n] */
static MmResult cmd_list_collisions(const char *p) {
    int fnbr = 0;
    p = list_redirect(p, &fnbr);
    if (!parse_is_end(p)) return kUnexpectedText;
    list_redirect_begin(fnbr);
    int list_cnt = 2;
    int groups = cmd_list_collision_domain("LOCAL", true, &list_cnt);
    groups += cmd_list_collision_domain("GLOBAL", false, &list_cnt);
    if (groups == 0) display_puts("No hash collisions found\r\n");
    return kOk;
}

/* qsort C-string comparison function */
static int cstring_cmp(const void *a, const void *b)  {
    const char **ia = (const char **)a;
    const char **ib = (const char **)b;
    return cstring_casecmp(*ia, *ib);
}

/** Reads [ALL] [#n] after LIST COMMANDS and LIST FUNCTIONS, which are never paged here. */
static MmResult cmd_list_tokens_args(const char *p) {
    const char *p2 = checkstring(p, "ALL");
    int fnbr = 0;
    p = list_redirect(p2 ? p2 : p, &fnbr);
    if (!parse_is_end(p)) return kUnexpectedText;
    list_redirect_begin(fnbr);
    return kOk;
}

static MmResult cmd_list_tokens(const char *title, const struct s_tokentbl *primary,
                                const char **secondary) {
    int width = -1, height = -1;
    ON_FAILURE_RETURN(display_get_size(false, &width, &height));

    int num_primary = 0;
    struct s_tokentbl *ptok = (struct s_tokentbl *) primary;
    while (ptok->name[0] != '\0') {
        if (ptok->fptr != cmd_dummy && keyword_on_device(ptok->devices)) num_primary++;
        ptok++;
    }

    int num_secondary = 0;
    const char **ptr = secondary;
    while (*ptr++) num_secondary++;

    const int total = num_primary + num_secondary;

    char **tbl = (char **) GetTempMemory(total * sizeof(char *));
    char *storage = (char *) GetTempMemory(total * 20);

    // Initialise char pointers.
    for (int i = 0; i < total; ++i) {
        tbl[i] = storage + i * 20;
    }

    // Copy primary items.
    ptok = (struct s_tokentbl *) primary;
    for (int i = 0; ptok->name[0] != '\0' && ptok->fptr != cmd_dummy; ++ptok) {
        if (keyword_on_device(ptok->devices)) strcpy(tbl[i++], ptok->name);
    }

    // Copy secondary items.
    char buf[STRINGSIZE];
    for (int i = num_primary; i < total; ++i) {
        sprintf(buf, "%s (*)", secondary[i - num_primary]);
        strcpy(tbl[i], buf);
    }

    // Sort the table.
    qsort(tbl, total, sizeof(char *), cstring_cmp);

    const int step = display_redirect ? 4 : width / 20;  // four columns in a file, as on the PicoMite
    for (int i = 0; i < total; i += step) {
        for (int k = 0; k < step; k++) {
            if (i + k < total) {
                display_puts(tbl[i + k]);
                if (k != (step - 1))
                    for (int j = strlen(tbl[i + k]); j < 19; j++) display_puts(" ");
            }
        }
        display_puts("\r\n");
    }
    sprintf(buf, "Total of %d %s using %d slots\r\n\r\n", total, title, num_primary);
    display_puts(buf);

    return kOk;
}

/** LIST COMMANDS [ALL] [#n] */
static MmResult cmd_list_commands(const char *p) {
    ON_FAILURE_RETURN(cmd_list_tokens_args(p));
    const char *secondary_commands[] = {
            // "foo",
            // "bar",
            (char *) NULL };
    return cmd_list_tokens("commands", commandtbl, secondary_commands);
}

/** LIST {CSUB|CSUBS} [ALL] */
static MmResult cmd_list_csubs(const char *p) {
    const char *p2 = checkstring(p, "ALL");
    const bool all = p2;
    p2 = p2 ? p2 : p;
    if (!parse_is_end(p2)) return kUnexpectedText;
    if (!CurrentFile[0]) return mmresult_ex(kError, "Nothing to list");

    // Make sure we are looking at the latest (on disk) version of the program,
    // but not in the program itself: loading it would take its variables away.
    if (!CurrentLinePtr) ON_FAILURE_RETURN(program_load_file(CurrentFile));

    program_list_csubs(all);

    return kOk;
}

/** LIST FLASH [ALL] */
static MmResult cmd_list_flash(const char *p) {
    const char *p2 = checkstring(p, "ALL");
    const bool all = p2;
    p2 = p2 ? p2 : p;
    if (!parse_is_end(p2)) return kUnexpectedText;
    if (!CurrentFile[0]) return mmresult_ex(kError, "Nothing to list");

    // Make sure we are looking at the latest (on disk) version of the program,
    // but not in the program itself: loading it would take its variables away.
    if (!CurrentLinePtr) ON_FAILURE_RETURN(program_load_file(CurrentFile));

    ListProgram(ProgMemory, all);
    display_puts("\r\n");

    return kOk;
}

/** LIST FUNCTIONS [ALL] [#n] */
static MmResult cmd_list_functions(const char *p) {
    ON_FAILURE_RETURN(cmd_list_tokens_args(p));
    const char *secondary_functions[] = {
            // "foo",
            // "bar",
            (char *) NULL };
    return cmd_list_tokens("functions", tokentbl, secondary_functions);
}

// The name LIST VARIABLES shows. The data of a STATIC is shown as its SUB or
// FUNCTION, a dot and the variable's name.
static void list_variable_name(const struct s_vartbl *var, char *out, size_t out_sz) {
    char name[MAXVARLEN + 1] = { 0 };
    memcpy(name, var->name, MAXVARLEN);                             // not terminated at MAXVARLEN
    out[0] = '\0';
    if (var->owner > 0) {
        char routine[MAXVARLEN + 1] = { 0 };
        memcpy(routine, funtbl[var->owner - 1].name, MAXVARLEN);
        cstring_cat(out, routine, out_sz);
        cstring_cat(out, ".", out_sz);
    }
    cstring_cat(out, name, out_sz);
}

// Orders the variables by that name, then by level, then by slot, so that
// equal names such as a local in each level of a recursion are all listed.
static int list_variable_compare(const void *a, const void *b) {
    const int ia = *(const int *) a, ib = *(const int *) b;
    char na[2 * MAXVARLEN + 2], nb[2 * MAXVARLEN + 2];
    list_variable_name(&vartbl[ia], na, sizeof(na));
    list_variable_name(&vartbl[ib], nb, sizeof(nb));
    const int c = strcmp(na, nb);
    if (c != 0) return c;
    const int la = vartbl_level(&vartbl[ia]), lb = vartbl_level(&vartbl[ib]);
    if (la != lb) return la - lb;
    return ia - ib;
}

/** LIST VARIABLES [ALL|GLOBAL|LOCAL] [#n], LIST VARIABLES level% */
static MmResult cmd_list_variables(const char *p) {
    int level = -1; // ALL
    int fnbr = 0;
    const char *p2;
    if ((p2 = checkstring(p, "ALL"))) {
        p = p2;
    } else if ((p2 = checkstring(p, "GLOBAL"))) {
        level = 0;
        p = p2;
    } else if ((p2 = checkstring(p, "LOCAL"))) {
        level = LocalIndex;
        p = p2;
    }
    p = list_redirect(p, &fnbr);
    if (!parse_is_end(p)) {
        if (p2 || fnbr) return kUnexpectedText;
        getargs(&p, 1, DELIM_COMMA);
        level = getint(argv[0], 0, 1000);
    }
    list_redirect_begin(fnbr);

    char name[2 * MAXVARLEN + 3];
    char type[15];
    char dimensions[STRINGSIZE];
    static int order[MAXVARS];
    int nbr = 0;
    int count = 0;

    for (int i = 0; i < MAXVARS; ++i) {
        if (!vartbl[i].type) continue;
        if (level != -1 && level != vartbl_level(&vartbl[i])) continue;
        order[nbr++] = i;
    }
    qsort(order, nbr, sizeof(order[0]), list_variable_compare);

    display_puts("+------------------------------------------------------------------------------+\r\n");
    display_puts("| Name                              | Type          | Level | Dimensions       |\r\n");
    display_puts("| --------------------------------- | ------------- | ----- | ---------------- |\r\n");
    for (int n = 0; n < nbr; ++n) {
        const struct s_vartbl *var = &vartbl[order[n]];
        list_variable_name(var, name, sizeof(name));

        // Add type extension to name.
        if (var->type & T_IMPLIED) {
            cstring_cat(name, "*", sizeof(name));
        } else {
            if (var->type & T_INT) cstring_cat(name, "%", sizeof(name));
            if (var->type & T_STR) cstring_cat(name, "$", sizeof(name));
            if (var->type & T_NBR) cstring_cat(name, "!", sizeof(name));
        }

        // Type.
        type[0] = '\0';
        if (var->type & T_CONST) cstring_cat(type, "CONST ", sizeof(type));
        if (var->type & T_PTR) cstring_cat(type, "PTR ", sizeof(type));
        if (var->type & T_INT) cstring_cat(type, "INT ", sizeof(type));
        if (var->type & T_STR) {
            cstring_cat(type, "STR ", sizeof(type));
            cstring_cat_int64(type, var->size, sizeof(type));
            cstring_cat(type, " ", sizeof(type));
        }
        if (var->type & T_NBR) cstring_cat(type, "NBR ", sizeof(type));
        if (var->type & T_STRUCT) {
            // As much of its name as the column holds.
            strncat(type, struct_type(var->size)->name, sizeof(type) - strlen(type) - 2);
            cstring_cat(type, " ", sizeof(type));
        }
        type[strlen(type) - 1] = '\0'; // Remove trailing space.

        // Dimensions.
        dimensions[0] = '\0';
        if (var->dims[0] == 0) {
            cstring_cat(dimensions, "-", STRINGSIZE);
        } else {
            for (int j = 0; j < MAXDIM; ++j) {
                if (var->dims[j] == 0) break;
                if (j != 0) cstring_cat(dimensions, ",", STRINGSIZE);
                cstring_cat_int64(dimensions, DimUpper(var->dims[j]), STRINGSIZE);
            }
        }

        sprintf(inpbuf, "| %-33s | %-13s | %-5d | %-16s | \r\n", name, type, vartbl_level(var),
                dimensions);
        display_puts(inpbuf);
        count++;
    }
    if (count == 0) {
        sprintf(inpbuf, "| %-33s | %-13s | %-5d | %-16s | \r\n", "No variables declared", "", 0, "");
        display_puts(inpbuf);
    }
    display_puts("+------------------------------------------------------------------------------+\r\n");

    return kOk;
}

/** The file as it is, for LIST ALL #n: its tabs kept, no line wrapped. */
static MmResult list_file_redirected(const char *filename, int to_fnbr) {
    const int fnbr = streamio_find_free();
    ON_FAILURE_RETURN(streamio_open(filename, "rb", fnbr));
    printer_listed(to_fnbr, filename);
    list_redirect_begin(to_fnbr);
    int last = '\n';
    while (!streamio_eof(fnbr)) {
        const int ch = streamio_getc(fnbr);
        if (ch == '\r') continue;
        if (ch == '\n') display_puts("\r\n");
        else display_putc((char) ch);
        last = ch;
    }
    if (last != '\n') display_puts("\r\n");
    return streamio_close(fnbr);
}

/** LIST [ALL [#n,]] file$ */
static MmResult cmd_list_default(const char *p) {
    // LOG_FN_ENTRY("p=%s", p);

    int width = -1, height = -1;
    ON_FAILURE_RETURN(display_get_size(false, &width, &height));

    const char *p2 = checkstring(p, "ALL");
    const bool all = p2;
    int to_fnbr = 0;
    p2 = p2 ? list_redirect(p2, &to_fnbr) : p;
    char *filename = GetTempStrMemory();
    if (parse_is_end(p2)) {
        if (!CurrentFile[0]) {
            return mmresult_ex(kError, "Nothing to list");
        } else if (FAILED(cstring_cpy(filename, CurrentFile, STRINGSIZE))) {
            return kFilenameTooLong;
        }
    } else {
        ON_FAILURE_RETURN(parse_filename(p2, filename, STRINGSIZE));
    }
    if (to_fnbr) return list_file_redirected(filename, to_fnbr);

    char line_buffer[STRINGSIZE];
    int list_count = 1;
    int fnbr = streamio_find_free();
    ON_FAILURE_RETURN(streamio_open(filename, "rb", fnbr));
    while (!streamio_eof(fnbr)) {
        memset(line_buffer, 0, STRINGSIZE);
        MMgetline(fnbr, line_buffer);
        for (size_t i = 0; i < strlen(line_buffer); i++) {
            if (line_buffer[i] == TAB) line_buffer[i] = ' ';
        }
        if (mmb_options.continuation_lines && (int) strlen(line_buffer) > width && width > 4) {
            // As on the PicoMite: a long line is split at a space or comma
            // into pieces that end with " _".
            const char *s = line_buffer;
            int len = strlen(s);
            const int n = width - 2;
            while (len > n) {
                int split = n - 1;
                while (split > 0 && s[split] != ' ' && s[split] != ',') split--;
                if (split == 0) split = n - 1;
                char piece[STRINGSIZE];
                memcpy(piece, s, split + 1);
                piece[split + 1] = '\0';
                display_puts(piece);
                display_puts(" _");
                ListNewLine(&list_count, all);
                s += split + 1;
                len -= split + 1;
            }
            display_puts(s);
        } else {
            display_puts(line_buffer);
            list_count += strlen(line_buffer) / width;
        }
        ListNewLine(&list_count, all);
    }

    // Ensure listing is followed by an empty line.
    if (strcmp(line_buffer, "") != 0) display_puts("\r\n");

    ON_FAILURE_LOG(streamio_close(fnbr));

    return display_flush();
}

void cmd_list(void) {
    thread_main_only();
    const char *p;
    skipspace(cmdline);

    MmResult result = kOk;
    if ((p = checkstring(cmdline, "COMMANDS"))) {
        result = cmd_list_commands(p);
    } else if ((p = checkstring(cmdline, "CSUB"))) {
        result = cmd_list_csubs(p);
    } else if ((p = checkstring(cmdline, "CSUBS"))) {
        result = cmd_list_csubs(p);
    } else if ((p = checkstring(cmdline, "FILES"))) {
        // LIST FILES
        cmd_files_internal(p);
    } else if ((p = checkstring(cmdline, "FLASH"))) {
        result = cmd_list_flash(p);
    } else if ((p = checkstring(cmdline, "FUNCTIONS"))) {
        result = cmd_list_functions(p);
    } else if ((p = checkstring(cmdline, "GRAPHICS"))) {
        // LIST GRAPHICS
        result = cmd_graphics_list(p);
    } else if ((p = checkstring(cmdline, "PROFILE CSV"))) {
        result = cmd_list_profile_csv(p);
    } else if ((p = checkstring(cmdline, "PROFILE"))) {
        result = cmd_list_profile(p);
    } else if (checkstring(cmdline, "PINS") || checkstring(cmdline, "SYSTEM I2C")) {
        // The PicoMite's pins and its I2C devices.
        ERROR_NOT_SUPPORTED_ON_PLATFORM;
    } else if ((p = checkstring(cmdline, "COLLISIONS"))) {
        result = cmd_list_collisions(p);
    } else if ((p = checkstring(cmdline, "TYPE"))) {
        // LIST TYPE [#n,] [name]
        int fnbr = 0;
        p = list_redirect(p, &fnbr);
        list_redirect_begin(fnbr);
        struct_list(p);
    } else if ((p = checkstring(cmdline, "OPTIONS"))) {
        // LIST OPTIONS
        cmd_option_list(p);
    } else if ((p = checkstring(cmdline, "VARIABLES"))) {
        result = cmd_list_variables(p);
    } else if ((p = checkstring(cmdline, "VARS"))) {
        result = cmd_list_variables(p);
    } else {
        result = cmd_list_default(cmdline);
    }
    ON_FAILURE_ERROR(result);
    list_redirect_end();
}
