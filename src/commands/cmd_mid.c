/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_mid.c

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

#include "../common/mmb4l.h"
#include "../core/tokentbl.h"

#define ERROR_SELECTION_EXCEEDS_LENGTH  error_throw_ex(kError, "Selection exceeds length of string")

void cmd_mid(void) {
    // Left hand side of expression.
    getargs(&cmdline, 5, DELIM_COMMA);
    if (argc != 3 && argc != 5) ERROR_ARGUMENT_COUNT;
    int size;
    char *sourcestring = string_to_change(argv[0], &size, "Expected a string");
    // Each checked against the length as it is then: a FUNCTION can change the string.
    const MMINTEGER first = getinteger(argv[2]);
    int_check(first, 1, sourcestring[0]);
    const MMINTEGER count = (argc == 5) ? getinteger(argv[4]) : -1;
    if (argc == 5) int_check(count, 0, sourcestring[0]);
    const int start = (int) first;
    int num = (int) count;
    if (start + (num < 0 ? 0 : num - 1) > sourcestring[0]) ERROR_SELECTION_EXCEEDS_LENGTH;

    cmdline = GetAssignedValue(cmdline);  // the '=' after the closing bracket, fixed in PicoMite ad5caaf

    // Right hand side of expression.
    skipspace(cmdline);
    char *value = getstring(cmdline);
    // A FUNCTION in the value, or in the numbers, can have made the string shorter.
    if (start + (num < 0 ? 0 : num - 1) > sourcestring[0]) ERROR_SELECTION_EXCEEDS_LENGTH;
    if (value == sourcestring) {
        // fixed in PicoMite 4f2fb43
        // MID$(a$, 2, 3) = a$: the end of a$ moves before it is copied.
        value = GetTempStrMemory();
        Mstrcpy(value, sourcestring);
    }
    char *p = &value[1];
    if (num == -1) {
        // Without a length as many characters are replaced as the string
        // holds from start on; its length stays.
        num = value[0];
        if (start + num - 1 > sourcestring[0]) num = sourcestring[0] - start + 1;
        memcpy(&sourcestring[start], p, num);
    } else if (num == value[0]) {
        memcpy(&sourcestring[start], p, num);
    } else {
        // As on the PicoMite: the selection is replaced by all of value,
        // and the string grows or shrinks by the difference.
        const int change = value[0] - num;
        if (sourcestring[0] + change > size) ERROR_STRING_TOO_LONG;
        memmove(&sourcestring[start + value[0]], &sourcestring[start + num],
                sourcestring[0] - (start + num - 1));
        sourcestring[0] += change;
        memcpy(&sourcestring[start], p, value[0]);
    }
}

/**
 * LMID(array%(), start [, num]) = s$: as MID$() = on a long string, as on the
 * PicoMite. Unlike its code, only the characters after the selection move,
 * so nothing is written past the long string's capacity.
 */
void cmd_lmid(void) {
    getargs(&cmdline, 5, DELIM_COMMA);
    if (argc != 3 && argc != 5) ERROR_ARGUMENT_COUNT;
    // The numbers and the value first: a FUNCTION in one of them can change the long string.
    const int64_t first = getinteger(argv[2]), count = (argc == 5) ? getinteger(argv[4]) : -1;

    cmdline = GetAssignedValue(cmdline);  // the '=' after the closing bracket, fixed in PicoMite ad5caaf
    skipspace(cmdline);
    if (!*cmdline) ERROR_SYNTAX;
    char *value = string_kept(getstring(cmdline), argv[0], E_END);
    const int vlen = (unsigned char) value[0];

    void *ptr1 = findvar(argv[0], V_FIND | V_EMPTY_OK);
    if (!(vartbl[VarIndex].type & T_INT)) ERROR_ARG_NOT_INTEGER_ARRAY(1);
    if (vartbl[VarIndex].dims[1] != 0) ERROR_INVALID_VARIABLE;
    if (vartbl[VarIndex].dims[0] <= 0) ERROR_ARG_NOT_INTEGER_ARRAY(1);
    if (vartbl[VarIndex].type & T_CONST) ERROR_CANNOT_CHANGE_A_CONSTANT;
    ERROR_ON_LONGSTRING_ELEMENT(ptr1);
    int64_t *dest = (int64_t *) ptr1;
    ERROR_ON_LONGSTRING_LENGTH(dest);
    char *ls = (char *) &dest[1];
    const int capacity = (DimUpper(vartbl[VarIndex].dims[0]) - mmb_options.base) * 8;
    const int length = (int) dest[0];
    int_check(first, 1, length);
    if (argc == 5) int_check(count, 0, length);
    const int start = (int) first - 1;  // 0-based from here
    int num = (int) count;
    if (num > 0 && start + num > length) ERROR_SELECTION_EXCEEDS_LENGTH;

    if (num == -1) {
        num = vlen;
        if (start + num > length) num = length - start;
        memcpy(&ls[start], &value[1], num);
    } else if (num == vlen) {
        memcpy(&ls[start], &value[1], num);
    } else {
        const int change = vlen - num;
        if (length + change > capacity) ERROR_STRING_TOO_LONG;
        memmove(&ls[start + vlen], &ls[start + num], length - (start + num));
        dest[0] += change;
        memcpy(&ls[start], &value[1], vlen);
    }
}

