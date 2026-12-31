/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_redim.c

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

#include <limits.h>
#include <string.h>

#include "../common/audio.h"
#include "../common/gui.h"
#include "../common/mmb4l.h"
#include "../common/utility.h"
#include "../core/maths.h"
#include "../core/structs.h"
#include "../core/vartbl.h"
#include "../core/thread.h"

// The bounds of "name(e1, e2)" evaluated once, into dims and as numbers into
// bounds ("name(10,20)"), the text the new array is made from: they may use the
// old array (REDIM PRESERVE a(BOUND(a()) * 2)), which is gone by then. old
// becomes "name()", to find the array by.
static void redim_parse(char *old, DIMTYPE *dims, char *bounds) {
    for (int k = 0; k < MAXDIM; k++) dims[k] = 0;
    char *open = strchr(old, '(');
    char *close = strrchr(old, ')');
    if (!open || !close || close < open) error_throw_legacy("Array dimensions");
    size_t b = (size_t) (open - old) + 1;
    memcpy(bounds, old, b);
    *close = '\0';
    const char *p = open + 1;
    int n = 0;
    while (*p) {
        skipspace(p);
        if (n == MAXDIM) error_throw_legacy("Array dimensions");
        char expr[STRINGSIZE];
        const char *end = skipexpression(p);
        memcpy(expr, p, (size_t) (end - p));
        expr[end - p] = '\0';
        MMINTEGER v = getinteger(expr);
        if (v < mmb_options.base || v > DIMTYPE_MAX) error_throw(kInvalidArrayDimensions);
        dims[n] = DimEncode((DIMTYPE) v);
        b += (size_t) sprintf(bounds + b, "%s%d", n ? "," : "", (int) v);
        n++;
        p = end;
        skipspace(p);
        if (*p == ',') p++;
        else if (*p) ERROR_SYNTAX;
    }
    if (n == 0) error_throw_legacy("Array dimensions");
    strcpy(bounds + b, ")");
    strcpy(open + 1, ")");
}

// The bytes an array of these bounds holds.
size_t redim_bytes(const struct s_vartbl *var) {
    size_t n = 1;
    for (int k = 0; k < MAXDIM && var->dims[k]; k++) n *= (size_t) (DimUpper(var->dims[k]) + 1 - mmb_options.base);
    if (var->type & T_STR) return n * (var->size + 1);
    if (var->type & T_STRUCT) return n * struct_type(var->size)->size;
    return n * sizeof(MMINTEGER);
}

/** What plays or shows this memory stops doing so. */
static void memory_goes(const char *memory, size_t bytes) {
    if (!memory) return;
    audio_forget_array(memory, bytes);
    gui_forget_array(memory, bytes);
}

void array_on_free(const struct s_vartbl *var) {
    memory_goes(var->val.s, redim_bytes(var));
}

// True when the bounds differ in the last one only: the first index varies
// fastest, so the others fix where each element lies and PRESERVE keeps them.
static bool redim_last_only(const DIMTYPE *in, const DIMTYPE *out) {
    int last_in = -1, last_out = -1;
    for (int k = MAXDIM - 1; k >= 0; k--) {
        if (last_in == -1 && in[k] != 0) last_in = k;
        if (last_out == -1 && out[k] != 0) last_out = k;
    }
    if (last_in != last_out) return false;
    for (int k = 0; k < last_in; k++) {
        if (in[k] != out[k]) return false;
    }
    return true;
}

// REDIM [PRESERVE] array(bounds) [, ...], as on the PicoMite and the CMM2 V8:
// a global array made again with the new bounds, of its type and (a string's)
// length; with PRESERVE it keeps its contents and only the last bound may change.
void cmd_redim(void) {
    thread_none();
    const char *tp = checkstring(cmdline, "PRESERVE");
    const bool preserve = (tp != NULL);
    if (!tp) tp = cmdline;
    getargs(&tp, (MAX_ARG_COUNT * 2) - 1, DELIM_COMMA);
    if ((argc & 0x01) == 0) ERROR_SYNTAX;

    for (int ii = 0; ii < argc; ii += 2) {
        char old[STRINGSIZE], bounds[STRINGSIZE];
        DIMTYPE newdims[MAXDIM];
        strcpy(old, argv[ii]);
        redim_parse(old, newdims, bounds);

        findvar(old, V_FIND | V_NOFIND_ERR | V_EMPTY_OK);
        struct s_vartbl *var = &vartbl[VarIndex];
        if (var->dims[0] == 0) error_throw_legacy("$ is not an array", argv[ii]);
        // ERASE's rule: the PicoMite's REDIM looks among the global variables.
        if (var->level != 0 || (var->type & T_PTR)) {
            char name[MAXVARLEN + 1];
            const char *p = old;
            ON_FAILURE_ERROR(parse_name(&p, name));
            error_throw_legacy("Cannot find $", name);
        }
        if (preserve && var->dims[0] > 0 && !redim_last_only(var->dims, newdims)) {
            error_throw_legacy("Only the last array index can be changed");
        }
        erase_check(VarIndex);
        variable_loops_end(VarIndex);

        const int type = (var->type & T_STRUCT) ? T_STRUCT | STRUCT_TYPE_BITS(var->size) : TypeMask(var->type);
        const int length = var->size;
        char *oldmemory = NULL;
        size_t oldsize = 0;
        if (preserve && var->dims[0] > 0) {
            oldmemory = var->val.s;
            oldsize = redim_bytes(var);
            var->val.s = NULL;  // kept for the copy, not freed with the record
            memory_goes(oldmemory, oldsize);
        }
        vartbl_delete(VarIndex);
        math_pid_check();

        if (type & T_STR) sprintf(bounds + strlen(bounds), " LENGTH %d", length);
        findvar(bounds, type | T_IMPLIED | V_FIND | V_DIM_VAR);
        DimUsed = true;
        if (oldmemory) {
            const size_t newsize = redim_bytes(&vartbl[VarIndex]);
            memcpy(vartbl[VarIndex].val.s, oldmemory, oldsize < newsize ? oldsize : newsize);
            FreeMemory(oldmemory);
        }
    }
}
