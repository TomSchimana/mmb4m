/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_rename.c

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
#include "../common/program.h"
#include "../core/tokentbl.h"
#include "../common/error.h"

/** The line of the label named at p, or NULL when there is no such label. */
static const char *restore_label_or_null(const char *p) {
    char name[MAXVARLEN + 1];
    int fun_idx = -1;
    if (FAILED(parse_name(&p, name))) return NULL;
    if (FAILED(funtbl_find(name, kLabel, &fun_idx))) return NULL;
    return funtbl[fun_idx].addr;
}

/**
 * RESTORE label
 * RESTORE <string expression>
 * RESTORE <number expression>
 */
void cmd_restore(void) {
    if (*cmdline == 0 || *cmdline == '\'') {
        // As in version 8: in the library's code its own DATA, which is behind the program's.
        const bool in_library = program_library_start && CurrentLinePtr >= program_library_start;
        NextDataLine = in_library ? program_library_start : ProgMemory;
        NextData = 0;
    }
    else {
        skipspace(cmdline);
        const FunctionToken funtok = tokentbl_peek(cmdline);
        if (funtok == '"') {
            // Restore target starts with a literal string.
            NextDataLine = findlabel(getCstring(cmdline));
            NextData = 0;
        }
        else if (isdigit(funtok)
                || funtok == tokenADD
                || funtok == tokenSUBTRACT
                || funtok == '.'
                || funtok == '&') {
            // Restore target starts with a number.
            NextDataLine = findline(getinteger(cmdline), true);
            NextData = 0;
        }
        else {
            // fixed in PicoMite 30b1503
            // A bare name (no brackets or suffix, nothing after it but a
            // comment) is the label of that name when there is one, else a
            // variable, else "Label not found"; anything else is evaluated
            // once: a string is a label, a number a line. findvar() cannot
            // probe the rest: it raises on a function's token, takes a user
            // FUNCTION's call for an array, and an array element for the
            // array.
            const char *e = skipvar(cmdline, true), *q = e;
            skipspace(q);
            const bool bare = isnamestart(*cmdline) && isnamechar(e[-1]) && (*q == 0 || *q == '\'');
            const char *label = bare ? restore_label_or_null(cmdline) : NULL;
            if (label) {
                NextDataLine = label;
            }
            else if (bare && findvar(cmdline, V_NOFIND_NULL) == NULL) {
                NextDataLine = findlabel(cmdline);  // neither: "Label not found"
            }
            else {
                MMFLOAT f = 0;
                MMINTEGER i64 = 0;
                char *s = NULL;
                int t = T_NOTYPE;
                evaluate(cmdline, &f, &i64, &s, &t, false);
                if (t & T_STR) {
                    char name[MAXSTRLEN + 1];
                    memcpy(name, s + 1, (unsigned char) s[0]);
                    name[(unsigned char) s[0]] = '\0';
                    NextDataLine = findlabel(name);
                }
                else {
                    NextDataLine = findline((t & T_NBR) ? FloatToInt64(f) : i64, true);
                }
            }
            NextData = 0;
        }
    }
}
