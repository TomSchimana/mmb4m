/*-*****************************************************************************

MMBasic for Linux (MMB4L)

context.c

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

#include "context.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "Commands.h"
#include "structs.h"
#include "vartbl.h"
#include "../common/mmb4l.h"
#include "../common/utility.h"

struct s_Context {
    struct s_vartbl *vars;  // The variable table; val.s of one with data is its address then.
    VarPart *parts;         // The part of an array that a parameter has.
    char **data;            // A copy of each one's data, or NULL.
    size_t *bytes;
    uint32_t *sums;         // Of a structure's TYPE; not for CHAIN, which leaves the variables as they are.
    int count;
    int free_idx;
    VarHashValue hashmap[VARS_HASHMAP_SIZE];
    int level;              // LocalIndex.
    int base;               // OPTION BASE.
    bool dim_used;
    struct s_forstack loops[MAXFORLOOPS + 1];  // The FOR loops: SAVE CONTEXT CLEAR takes their counters.
    int loop_count;
};

/** The bytes a variable has of its own on the heap: 0 for a number and for a pointer. */
static size_t context_data_size(const struct s_vartbl *var) {
    if (var->type == T_NOTYPE || (var->type & T_PTR) || var->dims[0] == -1) return 0;
    if (var->dims[0] == 0 && !(var->type & (T_STR | T_STRUCT))) return 0;
    size_t n = (var->type & T_STR) ? (size_t) var->size + 1
            : (var->type & T_STRUCT) ? (size_t) struct_type(var->size)->size : 8;
    for (int i = 0; i < MAXDIM && var->dims[i] != 0; i++) {
        n *= (size_t) (DimUpper(var->dims[i]) + 1 - mmb_options.base);
    }
    return n;
}

void context_free(Context **context) {
    if (!*context) return;
    if ((*context)->data) {
        for (int i = 0; i < (*context)->count; i++) free((*context)->data[i]);
    }
    free((*context)->data);
    free((*context)->bytes);
    free((*context)->sums);
    free((*context)->vars);
    free((*context)->parts);
    free(*context);
    *context = NULL;
}

MmResult context_save(Context **context, bool globals_only) {
    context_free(context);
    Context *c = (Context *) calloc(1, sizeof(Context));
    if (!c) return kOutOfMemory;
    *context = c;
    c->count = varcnt;
    c->free_idx = vartbl_free_idx;
    c->level = globals_only ? 0 : LocalIndex;
    c->base = mmb_options.base;
    c->dim_used = DimUsed;
    if (!globals_only) {
        c->loop_count = forindex;
        memcpy(c->loops, forstack, (size_t) forindex * sizeof(forstack[0]));
    }
    memcpy(c->hashmap, vartbl_hashmap, sizeof(c->hashmap));
    c->vars = (struct s_vartbl *) calloc((size_t) varcnt + 1, sizeof(struct s_vartbl));
    c->parts = (VarPart *) calloc((size_t) varcnt + 1, sizeof(VarPart));
    c->data = (char **) calloc((size_t) varcnt + 1, sizeof(char *));
    c->bytes = (size_t *) calloc((size_t) varcnt + 1, sizeof(size_t));
    c->sums = (uint32_t *) calloc((size_t) varcnt + 1, sizeof(uint32_t));
    if (!c->vars || !c->parts || !c->data || !c->bytes || !c->sums) {
        context_free(context);
        return kOutOfMemory;
    }
    for (int i = 0; i < varcnt; i++) {
        if (vartbl[i].type == T_NOTYPE) continue;
        if (globals_only && (vartbl[i].level != 0 || vartbl[i].owner != 0)) {
            c->hashmap[vartbl[i].hash] = DELETED_HASH;
            if (i < c->free_idx) c->free_idx = i;
            continue;
        }
        c->vars[i] = vartbl[i];
        c->parts[i] = vartbl_parts[i];
        c->bytes[i] = context_data_size(&vartbl[i]);
        if (!globals_only && (vartbl[i].type & T_STRUCT)) c->sums[i] = struct_type_sum(vartbl[i].size);
        if (c->bytes[i] == 0) continue;
        c->data[i] = (char *) malloc(c->bytes[i]);
        if (!c->data[i]) {
            context_free(context);
            return kOutOfMemory;
        }
        memcpy(c->data[i], vartbl[i].val.s, c->bytes[i]);
    }
    return kOk;
}

/** Is the variable at i still the one that was saved, its data of the same size ? */
static bool context_same_variable(const Context *c, int i) {
    const struct s_vartbl *now = &vartbl[i], *then = &c->vars[i];
    return i < varcnt && i < c->count && now->type == then->type && now->level == then->level && now->owner == then->owner
            && now->size == then->size && (now->dims[0] == 0 || mmb_options.base == c->base)
            && memcmp(now->dims, then->dims, sizeof(now->dims)) == 0
            && strncmp(now->name, then->name, MAXVARLEN) == 0;
}

static bool context_still_there(const Context *c, int i) {
    return context_same_variable(c, i) && vartbl[i].val.s;
}

MmResult context_restore(const Context *c) {
    if (!c) return mmresult_ex(kError, "No context saved");
    if (c->level != LocalIndex) {
        return mmresult_ex(kError, "The context was saved at another level of SUB or FUNCTION");
    }

    // Another program's TYPEs must fit the structures: they go by number.
    const int base = mmb_options.base;
    mmb_options.base = c->base;
    bool fits = true;
    for (int i = 0; fits && i < c->count; i++) {
        if (!(c->vars[i].type & T_STRUCT)) continue;
        fits = c->vars[i].size < struct_type_count
                && (!c->bytes[i] || context_data_size(&c->vars[i]) == c->bytes[i])
                && (!c->sums[i] || struct_type_sum(c->vars[i].size) == c->sums[i]);  // fixed in CMM2V1.5 f429d9e
    }
    mmb_options.base = base;
    if (!fits) return mmresult_ex(kError, "The TYPEs are not those of the saved structures");

    // Nothing has been changed yet: a global variable that goes may be a running SUB's argument.
    for (int i = 0; i < varcnt; i++) {
        if (vartbl[i].type != T_NOTYPE && vartbl[i].level == 0 && !context_same_variable(c, i)) erase_check(i);
    }

    // A loop that counts in what goes is over.
    for (int i = 0; i < varcnt; i++) {
        if (vartbl[i].type != T_NOTYPE && !context_same_variable(c, i)) variable_loops_end(i);
    }

    // The table as it was, with the memory of what is still there.
    char **memory = (char **) calloc((size_t) c->count + 1, sizeof(char *));
    if (!memory) return kOutOfMemory;
    for (int i = 0; i < c->count; i++) {
        if (c->bytes[i] && context_still_there(c, i)) {
            memory[i] = vartbl[i].val.s;
            vartbl[i].val.s = NULL;  // So that it is not freed below.
        }
    }
    for (int i = varcnt - 1; i >= 0; i--) {
        if (vartbl[i].type != T_NOTYPE) vartbl_delete(i);
    }
    memcpy(vartbl, c->vars, (size_t) c->count * sizeof(struct s_vartbl));
    memcpy(vartbl_parts, c->parts, (size_t) c->count * sizeof(VarPart));
    memcpy(vartbl_hashmap, c->hashmap, sizeof(vartbl_hashmap));
    varcnt = c->count;
    vartbl_symbols_sync();
    vartbl_free_idx = c->free_idx;
    mmb_options.base = c->base;
    DimUsed = c->dim_used;

    // Nothing points at the old memory if an allocation fails half way.
    for (int i = 0; i < c->count; i++) {
        if (c->bytes[i]) vartbl[i].val.s = memory[i];
    }
    for (int i = 0; i < c->count; i++) {
        if (!c->bytes[i]) continue;
        if (!memory[i]) {
            if ((size_t) FreeSpaceOnHeap() < c->bytes[i]) {
                free(memory);
                return kOutOfMemory;
            }
            memory[i] = vartbl[i].val.s = (char *) GetMemory(c->bytes[i]);
        }
        memcpy(memory[i], c->data[i], c->bytes[i]);
    }

    // A loop that SAVE CONTEXT CLEAR ended goes on, if it counts in a variable of its own. An element's or a member's
    // memory has gone.
    for (int i = 0; i < forindex && i < c->loop_count; i++) {
        const char *var = (const char *) c->loops[i].var;
        if (!forstack[i].var && forstack[i].forptr == c->loops[i].forptr && forstack[i].level == c->loops[i].level
                && var >= (const char *) vartbl && var < (const char *) (vartbl + MAXVARS)) {
            forstack[i].var = c->loops[i].var;
        }
    }

    // What pointed into the data of a variable points there again.
    for (int i = 0; i < c->count; i++) {
        if (!(vartbl[i].type & T_PTR)) continue;
        const char *target = c->vars[i].val.s;
        for (int k = 0; k < c->count; k++) {
            if (c->bytes[k] && target >= c->vars[k].val.s && target < c->vars[k].val.s + c->bytes[k]) {
                vartbl[i].val.s = memory[k] + (target - c->vars[k].val.s);
                break;
            }
        }
    }
    free(memory);
    return kOk;
}
