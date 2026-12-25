/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_calc.c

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

#include "../common/mmb4l.h"
#include "../common/display.h"
#include "../common/error.h"

// CALC expression, version 8's: prints its value and keeps a number in MM.ANSWER, a variable, for
// the next one. An expression typed on its own at the prompt is this command, see main.c.
void cmd_calc(void) {
    MMFLOAT f = 0.0;
    MMINTEGER i64 = 0;
    char *s = NULL;
    int t = T_NOTYPE;
    checkend(evaluate(cmdline, &f, &i64, &s, &t, false));

    if (t & T_STR) {
        char *text = GetTempStrMemory();
        Mstrcpy(text, s);
        MtoC(text);
        display_puts(text);
        display_puts("\r\n");
        return;
    }

    MMFLOAT *answer = (MMFLOAT *) findvar("MM.ANSWER", V_NOFIND_NULL);
    if (!answer || !(vartbl[VarIndex].type & T_NBR)) {
        answer = (MMFLOAT *) findvar("MM.ANSWER", V_FIND | V_DIM_VAR | T_NBR | T_IMPLIED);
    }
    char buf[STRINGSIZE] = " ";
    if (t & T_NBR) {
        *answer = f;
        FloatToStr(buf + (f >= 0 ? 1 : 0), f, 0, STR_AUTO_PRECISION, ' ');
    } else {
        *answer = (MMFLOAT) i64;
        IntToStr(buf + (i64 >= 0 ? 1 : 0), i64, 10);
    }
    display_puts(buf);
    display_puts("\r\n");
}
