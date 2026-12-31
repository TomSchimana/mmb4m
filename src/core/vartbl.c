/*-*****************************************************************************

MMBasic for Linux (MMB4L)

vartbl.c

Copyright 2021-2022 Geoff Graham, Peter Mather and Thomas Hugo Williams.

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

#include "thread.h"
#include "vartbl.h"
#include "../common/hash.h"
#include "../common/mmb4l.h"

#include <assert.h>
#include <limits.h>
#include <string.h>

bool vartbl_init_called = false;
struct s_vartbl vartbl[MAXVARS + MAX_STRUCT_VIEWS];
VarHashValue vartbl_hashmap[VARS_HASHMAP_SIZE];
int vartbl_free_idx = 0;
int16_t vartbl_owner = 0;
int varcnt = 0;
int struct_sizes[255] = { 0 };
int struct_write_back_count = 0;

#define MAX_SYMBOLS   8192
#define SYMBOLS_HASH  16384

static bool symbols_on = false;
static int symbol_count = 0;
static uint16_t symbol_hash[MAX_SYMBOLS];           // where its variables start in vartbl_hashmap[]
static char (*symbol_names)[MAXVARLEN] = NULL;
static int16_t *symbol_hashmap = NULL;              // the symbol + 1 or 0
int16_t vartbl_symbol_first[MAX_SYMBOLS];
int16_t vartbl_symbol_next[MAXVARS];
static int16_t symbol_prev[MAXVARS];
static int16_t symbol_of[MAXVARS];

static inline bool vartbl_same_name(const char *a, const char *b);

/** The place of a name in symbol_hashmap[], its own or the free one it would get. */
static uint32_t symbol_slot(const char *name) {
    uint32_t slot = (uint32_t) hash_cstring(name, MAXVARLEN) % SYMBOLS_HASH;
    while (symbol_hashmap[slot] && !vartbl_same_name(name, symbol_names[symbol_hashmap[slot] - 1])) {
        slot = (slot + 1) % SYMBOLS_HASH;
    }
    return slot;
}

static void symbol_link(int var_idx, int symbol) {
    symbol_of[var_idx] = (int16_t) symbol;
    if (symbol < 0) return;
    const int16_t first = vartbl_symbol_first[symbol];
    vartbl_symbol_next[var_idx] = first;
    symbol_prev[var_idx] = -1;
    if (first >= 0) symbol_prev[first] = (int16_t) var_idx;
    vartbl_symbol_first[symbol] = (int16_t) var_idx;
}

static void symbol_unlink(int var_idx) {
    const int symbol = symbol_of[var_idx];
    if (symbol < 0) return;
    const int16_t next = vartbl_symbol_next[var_idx], prev = symbol_prev[var_idx];
    if (prev >= 0) vartbl_symbol_next[prev] = next; else vartbl_symbol_first[symbol] = next;
    if (next >= 0) symbol_prev[next] = prev;
    symbol_of[var_idx] = -1;
}

void vartbl_symbols_sync(void) {
    if (!symbols_on) return;
    memset(vartbl_symbol_first, 0xFF, sizeof(vartbl_symbol_first));
    for (int i = 0; i < MAXVARS; i++) {
        symbol_link(i, i < varcnt && vartbl[i].type != T_NOTYPE
                ? symbol_hashmap[symbol_slot(vartbl[i].name)] - 1 : -1);
    }
}

MmResult vartbl_symbols(bool on) {
    symbols_on = false;
    symbol_count = 0;
    if (!on) return kOk;
    if (!symbol_names) symbol_names = malloc((size_t) MAX_SYMBOLS * MAXVARLEN);
    if (!symbol_hashmap) symbol_hashmap = malloc(SYMBOLS_HASH * sizeof(symbol_hashmap[0]));
    if (!symbol_names || !symbol_hashmap) return kOutOfMemory;
    memset(symbol_hashmap, 0, SYMBOLS_HASH * sizeof(symbol_hashmap[0]));
    symbols_on = true;
    vartbl_symbols_sync();
    return kOk;
}

int vartbl_symbol(const char *name) {
    const uint32_t slot = symbol_slot(name);
    if (symbol_hashmap[slot]) return symbol_hashmap[slot] - 1;
    if (symbol_count == MAX_SYMBOLS) return -1;
    const int symbol = symbol_count++;
    strncpy(symbol_names[symbol], name, MAXVARLEN);
    symbol_hashmap[slot] = (int16_t) (symbol + 1);
    symbol_hash[symbol] = (uint16_t) (hash_cstring(name, MAXVARLEN) % VARS_HASHMAP_SIZE);
    vartbl_symbol_first[symbol] = -1;
    // The variables of that name made before it was used in what is translated.
    for (int i = 0; i < varcnt; i++) {
        if (vartbl[i].type != T_NOTYPE && vartbl_same_name(name, vartbl[i].name)) symbol_link(i, symbol);
    }
    return symbol;
}

void vartbl_init() {
    assert(!vartbl_init_called);
    varcnt = 0;
    vartbl_free_idx = 0;
    memset(vartbl, 0, MAXVARS * sizeof(struct s_vartbl));
    memset(vartbl_parts, 0, sizeof(vartbl_parts));
    memset(vartbl_hashmap, 0xFF, sizeof(vartbl_hashmap));
    vartbl_init_called = true;
}

MmResult vartbl_add(
        const char *name,
        uint8_t type,
        int level,
        DIMTYPE* dims,
        uint8_t slen,
        int *var_idx) {

    // if (strcmp(name, "A") == 0) {
    //     printf("vartbl_add(name='%s', type=%d, level=%d, slen=%d, ...)\n", name, type, level, slen);
    // }

    *var_idx = -1;

    assert(vartbl_init_called);
    assert((type & (T_STR | T_STRUCT)) || (slen == 0));
    assert(!(type & T_STR) || (slen > 0));

    // The T_PTR flag is expected to be only set after a variable has
    // already been added to the table.
    assert(!(type & T_PTR));

    // Find a free slot.
    while (vartbl_free_idx < varcnt
            && vartbl[vartbl_free_idx].type != T_NOTYPE) {
        vartbl_free_idx++;
    }

    //printf("vartbl_free_idx = %d\n", vartbl_free_idx);

    if (vartbl_free_idx == MAXVARS) return kTooManyVariables;

    // In theory verify sufficient variable memory is available and/or allocate
    // more. However in practice MMB4L uses a fixed sized variable table so this
    // is unnecessary.
#if 0
    if (vartbl_free_idx == varcnt) {
        m_alloc(M_VAR, (varcnt + 1) * sizeof(struct s_vartbl));
    }
#endif

    // IMPORTANT! This code assumes that the slot in the variable table has
    //            already been zeroed out either during the initialisation
    //            of the table or when the variable previously occupying the
    //            slot was deleted.

    // First try to allocate any heap memory required by the variable;
    // this may report an out-of-memory error in which case we do not
    // want to have left a half constructed variable in the table.
    size_t heap_sz = 0;
    if (dims) {
        if (dims[0] != -1) {
            if (type & T_INT) {
                heap_sz = sizeof(MMINTEGER);
            } else if (type & T_NBR) {
                heap_sz = sizeof(MMFLOAT);
            } else if (type & T_STR) {
                heap_sz = (slen + 1);
            } else if (type & T_STRUCT) {
                heap_sz = struct_sizes[slen];  // here slen is the index of its type
            }

            for (int ii = 0; ii < MAXDIM && dims[ii] != 0; ++ii) {
                if (DimUpper(dims[ii]) < mmb_options.base) return kInvalidArrayDimensions;
                heap_sz *= (DimUpper(dims[ii]) + 1 - mmb_options.base);
                // With int bounds the product can pass what size_t holds;
                // anything beyond the heap cannot be allocated anyway.
                if (heap_sz > memory_get_heap_size()) return kOutOfMemory;
            }
        } else {
            // "Empty" array used for fun/sub parameter lists.
            // Don't allocate any heap memory.
        }
    } else if (type & T_STR) {
        heap_sz = slen + 1;
    } else if (type & T_STRUCT) {
        heap_sz = struct_sizes[slen];
    }

    *var_idx = vartbl_free_idx;

    // Memory allocated by GetMemory will have been zeroed out.
    // TODO: At the moment GetMemory() will do a longjmp if there is an error,
    //       it would be better if it returned an error code which we could
    //       handle later.
    vartbl[*var_idx].val.s = heap_sz == 0 ? NULL : GetMemory(heap_sz);

    // Copy a maximum of MAXVARLEN characters,
    // a maximum length stored name will not be '\0' terminated.
    strncpy(vartbl[*var_idx].name, name, MAXVARLEN);

    vartbl[*var_idx].type = type;
    vartbl[*var_idx].level = LEVEL_LOW(level);
    vartbl[*var_idx].level_high = LEVEL_HIGH(level);
    vartbl[*var_idx].owner = vartbl_owner;
    vartbl[*var_idx].size = slen;

    // Copy dimension data.
    if (dims) {
        memcpy(vartbl[*var_idx].dims, dims, MAXDIM * sizeof(DIMTYPE));
    }

    // Increment because next time this is called there is no point in
    // looking in a slot we have just used.
    vartbl_free_idx++;

    // If we have used a new slot then we increment 'varcnt'.
    if (vartbl_free_idx > varcnt) varcnt++;

    // Record variable in the hashmap.
    VarHashValue hash = hash_cstring(name, MAXVARLEN) % VARS_HASHMAP_SIZE;
    VarHashValue original_hash = hash;
    while (vartbl_hashmap[hash] >= 0) {
        hash = (hash + 1) % VARS_HASHMAP_SIZE;
        if (hash == original_hash) {
            *var_idx = -1;
            return kHashmapFull; // Should never happen in production because
                                 // the hashmap is larger than the variable table.
        }
    }
    vartbl_hashmap[hash] = *var_idx;
    vartbl[*var_idx].hash = hash;
    if (symbols_on) symbol_link(*var_idx, symbol_hashmap[symbol_slot(vartbl[*var_idx].name)] - 1);

    return kOk;
}

MmResult vartbl_add_symbol(int symbol, uint8_t type, int level, uint8_t size, int *var_idx) {
    while (vartbl_free_idx < varcnt && vartbl[vartbl_free_idx].type != T_NOTYPE) vartbl_free_idx++;
    if (vartbl_free_idx == MAXVARS) return kTooManyVariables;
    const int i = *var_idx = vartbl_free_idx++;
    if (vartbl_free_idx > varcnt) varcnt++;
    struct s_vartbl *v = &vartbl[i];  // zeroed, as in vartbl_add()
    memcpy(v->name, symbol_names[symbol], MAXVARLEN);
    v->type = type;
    v->level = LEVEL_LOW(level);
    v->level_high = LEVEL_HIGH(level);
    v->size = size;
    int hash = symbol_hash[symbol];
    while (vartbl_hashmap[hash] >= 0) hash = (hash + 1) % VARS_HASHMAP_SIZE;  // it is larger than the table
    vartbl_hashmap[hash] = i;
    v->hash = hash;
    symbol_link(i, symbol);
    return kOk;
}

VarPart vartbl_parts[MAXVARS];

bool vartbl_in_part(const struct s_vartbl *var, int dim, int64_t offset) {
    const VarPart *part = vartbl_part_of(var);  // NULL for all but a parameter
    return part && dim == part->dim && offset < part->left;
}

void (*vartbl_on_free)(const struct s_vartbl *var) = NULL;

void vartbl_delete(int var_idx) {

    assert(vartbl_init_called);
    assert(var_idx >= 0);

    if (var_idx >= varcnt) return;

    //printf("vartbl_delete(%d = %s)\n", var_idx, vartbl[var_idx].name);

    vartbl_hashmap[vartbl[var_idx].hash] = DELETED_HASH;
    if (symbols_on) symbol_unlink(var_idx);

    // FreeMemory associated with string and array variables unless they are pointers.
    if (vartbl[var_idx].type & T_PTR) {
        vartbl_parts[var_idx].left = 0;
    } else if ((vartbl[var_idx].type & (T_STR | T_STRUCT)) || vartbl[var_idx].dims[0] != 0) {
        if (vartbl_on_free && ((vartbl[var_idx].type & T_STRUCT) || vartbl[var_idx].dims[0])) vartbl_on_free(vartbl + var_idx);
        FreeMemory(vartbl[var_idx].val.s); // Free any memory (if allocated).
    }
    memset(vartbl + var_idx, 0x0, sizeof(struct s_vartbl));
    if (var_idx == varcnt - 1) varcnt--;
    if (var_idx < vartbl_free_idx) vartbl_free_idx = var_idx;
}

void vartbl_delete_all(int level) {

    assert(vartbl_init_called);

    // We traverse the table in reverse so that 'varcnt' will be decremented
    // as much as possible.
    const int original_count = varcnt;
    const int limit = level == 0 ? INT_MAX : (level / LEVELS_PER_THREAD + 1) * LEVELS_PER_THREAD;
    for (int ii = original_count - 1; ii >= 0; --ii) {
        const int its_level = vartbl_level(&vartbl[ii]);
        if (its_level >= level && its_level < limit) {
            vartbl_delete(ii);
        }
    }

    // When deleting ALL variables including globals then mark all the hashmap
    // slots as UNUSED and not just DELETED.
    if (level == 0) {
        assert(varcnt == 0);
        memset(vartbl_hashmap, 0xFF, sizeof(vartbl_hashmap));
    }
}

/** Is it strncmp(a, b, MAXVARLEN) == 0 ? Most names are too short for the call to pay. */
static inline bool vartbl_same_name(const char *a, const char *b) {
    for (int i = 0; i < MAXVARLEN; i++) {
        if (a[i] != b[i]) return false;
        if (a[i] == '\0') return true;
    }
    return true;
}

MmResult vartbl_find(
        const char *name, int level, int *var_idx, int *global_idx) {

    assert(vartbl_init_called);

//    printf("vartbl_find(\"%s\", %d, ...)\n", name, level);

    *var_idx = -1;
    int tmp;  // So we don't have to keep checking if global_idx is NULL or not.
    if (!global_idx) global_idx = &tmp;
    *global_idx = -1;

    MmResult result = kVariableNotFound;
    VarHashValue hash = hash_cstring(name, MAXVARLEN) % VARS_HASHMAP_SIZE;
    VarHashValue original_hash = hash;
    const uint8_t low = LEVEL_LOW(level), high = LEVEL_HIGH(level);

    do {
        *var_idx = vartbl_hashmap[hash];
        if (*var_idx == UNUSED_HASH) break;

        if (*var_idx != DELETED_HASH) {
            // TODO: check 'vartbl' entry is valid.
            assert(vartbl[*var_idx].type != T_NOTYPE);

            // Compare 'name' with referenced 'vartbl' entry.
            // Both names should be in upper-case, but if they are MAXVARLEN
            // chars long then they are not NULL terminated.
            const struct s_vartbl *var = &vartbl[*var_idx];
            if (var->owner == vartbl_owner && vartbl_same_name(name, var->name)) {
                if (var->level == 0) *global_idx = *var_idx;
                if (var->level == low && var->level_high == high) {
                    result = kOk;
                    break;
                }
            }
        }

        hash = (hash + 1) % VARS_HASHMAP_SIZE;
    } while (hash != original_hash);

    return result;
}
