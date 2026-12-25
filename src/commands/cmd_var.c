/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_var.c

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

// VAR SAVE, RESTORE and CLEAR, as in version 8. The boards keep the variables
// in flash; here they are in the file "variables" in MMBasic's own directory:
// a line that says what it is, then for each its type, name, LENGTH, number of
// bytes and data.

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "../common/cstring.h"
#include "../common/error.h"
#include "../common/file.h"
#include "../common/mmb4l.h"
#include "../common/path.h"
#include "../core/vartbl.h"

#define VAR_HEADER  "MMBasic variables 1\n"
#define VAR_ARRAY   0x80

typedef struct {
    char name[MAXVARLEN + 1];
    uint8_t type;    // T_INT, T_NBR or T_STR, with T_IMPLIED if it was declared without a suffix; VAR_ARRAY.
    uint8_t size;    // The maximum length of a string.
    uint32_t bytes;
} VarRecord;

static void var_filename(char *path, const char *suffix) {
    ON_FAILURE_ERROR(file_get_config_dir(path, PATH_MAX));
    ON_FAILURE_ERROR(path_mkdir(path));
    char name[32];
    snprintf(name, sizeof(name), "variables%s", suffix);
    ON_FAILURE_ERROR(file_append_path(path, name, PATH_MAX));
}

/** Reads the next record, false at the end of the file. */
static bool var_read_record(FILE *f, VarRecord *r) {
    memset(r, 0, sizeof(*r));
    int n;
    if (fread(&r->type, 1, 1, f) != 1 || fread(&r->size, 1, 1, f) != 1 || (n = fgetc(f)) == EOF
            || n > MAXVARLEN || fread(r->name, 1, (size_t) n, f) != (size_t) n
            || fread(&r->bytes, sizeof(r->bytes), 1, f) != 1) return false;
    return true;
}

static bool var_write_record(FILE *f, const VarRecord *r, const char *data) {
    const int n = (int) strlen(r->name);
    return fwrite(&r->type, 1, 1, f) == 1 && fwrite(&r->size, 1, 1, f) == 1 && fputc(n, f) != EOF
            && fwrite(r->name, 1, (size_t) n, f) == (size_t) n && fwrite(&r->bytes, sizeof(r->bytes), 1, f) == 1
            && fwrite(data, 1, r->bytes, f) == r->bytes;
}

/** Opens the file and steps over its first line; NULL if nothing has been saved. */
static FILE *var_open(void) {
    char path[PATH_MAX], header[sizeof(VAR_HEADER)] = { 0 };
    var_filename(path, "");
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fread(header, 1, sizeof(VAR_HEADER) - 1, f) != sizeof(VAR_HEADER) - 1 || strcmp(header, VAR_HEADER) != 0) {
        fclose(f);
        error_throw_ex(kError, "The saved variables cannot be read");
        return NULL;
    }
    return f;
}

static void cmd_var_clear(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    char path[PATH_MAX];
    var_filename(path, "");
    (void) remove(path);
}

/** VAR SAVE var [, array()] ...: adds them to what is saved, or puts the new values in place of the old. */
static void cmd_var_save(const char *p) {
    getargs(&p, (MAX_ARG_COUNT * 2) - 1, DELIM_COMMA);
    if ((argc & 1) == 0) ERROR_SYNTAX;

    // Everything is checked before the file is written.
    VarRecord *records = (VarRecord *) GetTempMemory(MAX_ARG_COUNT * sizeof(VarRecord));
    const char **data = (const char **) GetTempMemory(MAX_ARG_COUNT * sizeof(char *));
    int count = 0;
    for (int i = 0; i < argc; i += 2, count++) {
        checkend(skipvar(argv[i], false));
        data[count] = (const char *) findvar(argv[i], V_NOFIND_ERR | V_EMPTY_OK);
        const struct s_vartbl *var = &vartbl[VarIndex];
        if ((var->type & (T_CONST | T_PTR | T_STRUCT)) || var->level != 0 || VarIndex >= MAXVARS) {
            ERROR_INVALID_VARIABLE;
        }
        // An array as array(), not one of its elements.
        if (var->dims[0] != 0) {
            const char *q = strchr(argv[i], '(');
            for (q++; *q == ' '; q++) { }
            if (*q != ')') ERROR_INVALID_VARIABLE;
        }
        VarRecord *r = &records[count];
        memcpy(r->name, var->name, MAXVARLEN);
        r->type = (uint8_t) (var->type & (T_INT | T_NBR | T_STR | T_IMPLIED));
        r->size = var->size;
        r->bytes = (var->type & T_STR) ? var->size + 1 : 8;
        if (var->dims[0] != 0) {
            r->type |= VAR_ARRAY;
            for (int d = 0; d < MAXDIM && var->dims[d] != 0; d++) {
                r->bytes *= (uint32_t) (DimUpper(var->dims[d]) + 1 - mmb_options.base);
            }
        }
    }

    char path[PATH_MAX], new_path[PATH_MAX];
    var_filename(path, "");
    var_filename(new_path, ".new");
    FILE *in = var_open();
    FILE *out = fopen(new_path, "wb");
    if (!out) {
        const MmResult result = errno;
        if (in) fclose(in);
        ON_FAILURE_ERROR(result);
    }
    bool ok = fputs(VAR_HEADER, out) >= 0;
    VarRecord r;
    while (ok && in && var_read_record(in, &r)) {
        bool replaced = false;
        for (int i = 0; i < count; i++) replaced |= strcmp(records[i].name, r.name) == 0;
        if (replaced) {
            ok = fseek(in, (long) r.bytes, SEEK_CUR) == 0;
            continue;
        }
        char *copy = (char *) malloc(r.bytes);
        ok = copy && fread(copy, 1, r.bytes, in) == r.bytes && var_write_record(out, &r, copy);
        free(copy);
    }
    for (int i = 0; ok && i < count; i++) ok = var_write_record(out, &records[i], data[i]);
    if (in) fclose(in);
    ok = (fclose(out) == 0) && ok;
    if (!ok || rename(new_path, path) != 0) {
        (void) remove(new_path);
        error_throw_ex(kError, "Cannot save the variables");
    }
}

/** VAR RESTORE: a number or string not there yet is created, an array has to be there. */
static void cmd_var_restore(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
    FILE *f = var_open();
    if (!f) return;

    // Read whole first: finding a variable can end in an error, which leaves the file open.
    fseek(f, 0, SEEK_END);
    const long end = ftell(f);
    fseek(f, sizeof(VAR_HEADER) - 1, SEEK_SET);
    char *data = (char *) GetTempMemory((size_t) end + 1);
    VarRecord *records = NULL;
    int count = 0;
    for (int pass = 0; pass < 2; pass++) {
        VarRecord r;
        int n = 0;
        size_t used = 0;
        fseek(f, sizeof(VAR_HEADER) - 1, SEEK_SET);
        while (var_read_record(f, &r) && used + r.bytes <= (size_t) end) {
            if (fread(data + used, 1, r.bytes, f) != r.bytes) break;
            used += r.bytes;
            if (pass == 1) records[n] = r;
            n++;
        }
        if (pass == 0) {
            count = n;
            records = (VarRecord *) GetTempMemory((size_t) (count + 1) * sizeof(VarRecord));
        }
    }
    fclose(f);

    for (int i = 0; i < count; i++) {
        const VarRecord *r = &records[i];
        const bool array = r->type & VAR_ARRAY;
        const int type = r->type & (T_INT | T_NBR | T_STR);
        char name[MAXVARLEN + 4];
        snprintf(name, sizeof(name), "%s%s%s", r->name,
                 (r->type & T_IMPLIED) ? "" : type == T_INT ? "%" : type == T_STR ? "$" : "!", array ? "()" : "");
        // One that is not there yet is made, under OPTION EXPLICIT too, as a global.
        const char *base = r->name;
        int idx = -1;
        char *to = NULL;
        if (FAILED(vartbl_find(base, GLOBAL_VAR, &idx, NULL))) {
            if (array) {
                error_throw_ex(kError, "Cannot find $", name);
                return;
            }
            to = (char *) findvar(name, (r->type & T_IMPLIED ? type | T_IMPLIED : 0) | V_FIND | V_DIM_VAR);
            idx = VarIndex;
            if (type == T_STR) vartbl[idx].size = r->size;  // its LENGTH
        } else {
            to = (vartbl[idx].type & T_STR) || vartbl[idx].dims[0] != 0
                    ? vartbl[idx].val.s : (char *) &vartbl[idx].val.i;
        }
        const struct s_vartbl *var = &vartbl[idx];
        if (TypeMask(var->type) != type || (var->dims[0] != 0) != array) {
            error_throw_ex(kError, "$ type conflict", name);
            return;
        }
        if (var->type & T_CONST) {
            error_throw_ex(kError, "$ is a constant", name);
            return;
        }
        uint32_t bytes = (type == T_STR) ? var->size + 1 : 8;
        for (int d = 0; d < MAXDIM && var->dims[d] != 0; d++) {
            bytes *= (uint32_t) (DimUpper(var->dims[d]) + 1 - mmb_options.base);
        }
        if (bytes != r->bytes) ERROR_ARRAY_SIZE_MISMATCH;
        memcpy(to, data, bytes);
        data += bytes;
    }
}

void cmd_var(void) {
    const char *p;
    if ((p = checkstring(cmdline, "SAVE"))) cmd_var_save(p);
    else if ((p = checkstring(cmdline, "RESTORE"))) cmd_var_restore(p);
    else if ((p = checkstring(cmdline, "CLEAR"))) cmd_var_clear(p);
    else ERROR_SYNTAX;
}
