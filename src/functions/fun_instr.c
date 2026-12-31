/*-*****************************************************************************

MMBasic for Linux (MMB4L)

fun_linstr.c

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

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "../common/mmb4l.h"

// syntax:  nbr = INSTR([start,] string1, string2)
//          find the position of string2 in string1 starting at start chars in string1
//          nbr = INSTR([start,] string1, pattern, size)
//          the same for a regular expression; size is given the length of the match
// returns an integer
void fun_instr(void) {
    char *s1 = NULL, *s2 = NULL;
    int start = 0;
    getargs(&ep, 7, DELIM_COMMA);

    if(argc == 5 || argc == 7) {
        // The first argument is evaluated once: a string there is version 8's
        // regular expression form INSTR(s$, pattern$, size), a number the start
        // as getint() takes it, for INSTR(start, s$, pattern$, size) too.
        MMFLOAT f = 0.0;
        MMINTEGER i64 = 0;
        char *s = NULL;
        int t = T_NOTYPE;
        evaluate(argv[0], &f, &i64, &s, &t, false);
        if (t & T_STR) {
            if (argc != 5) ERROR_SYNTAX;
            s1 = GetTempStrMemory();
            Mstrcpy(s1, s);
            iret = parse_regex_search(s1 + 1, *(unsigned char *) s1, 0, parse_regex_pattern(argv[2]), argv[4]);
            targ = T_INT;
            return;
        }
        const MMINTEGER i = (t & T_NBR) ? FloatToInt64(f) : i64;
        if (i < 1 || i > MAXSTRLEN + 1) {
            char buf[STRINGSIZE];
            sprintf(buf, "%" PRId64 " is invalid (valid is 1 to %d)", i, MAXSTRLEN + 1);
            error_throw_legacy("$", buf);
        }
        start = (int) i - 1;
        s1 = getstring_kept(argv, argc, 2);
        if (argc == 7) {
            const char *pattern = parse_regex_pattern(argv[4]);
            iret = parse_regex_search(s1 + 1, *(unsigned char *) s1, start, pattern, argv[6]);
            targ = T_INT;
            return;
        }
        s2 = getstring(argv[4]);
    }
    else if(argc == 3) {
        start = 0;
        s1 = getstring_kept(argv, argc, 0);
        s2 = getstring(argv[2]);
    }
    else {
        error_throw_legacy("Argument count");
    }

    targ = T_INT;
    if(start > *s1 - *s2 + 1 || *s2 == 0)
        iret = 0;
    else {
        // find s2 in s1 using MMBasic strings
        int i;
        for(i = start; i < *s1 - *s2 + 1; i++) {
            if(memcmp(s1 + i + 1, s2 + 1, *s2) == 0) {
                iret = i + 1;
                return;
            }
        }
    }
    iret = 0;
}
