/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_continue.c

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

#include "../common/mmb4l.h"
#include "../core/Commands.h"
#include "../core/tokentbl.h"

void cmd_continue(void) {
    if (tokentbl_peek(cmdline) == tokenFOR) {
        if(forindex == 0 || IsLoopOfCaller(forstack[forindex - 1].level, forstack[forindex - 1].forptr, forstack[forindex - 1].nextptr)) error_throw_legacy("No FOR loop is in effect");
        nextstmt = forstack[forindex - 1].nextptr;
        line_after_jump();
        return;
    }
    if(checkstring(cmdline, "DO")) {
        if(doindex == 0 || IsLoopOfCaller(dostack[doindex - 1].level, dostack[doindex - 1].doptr, dostack[doindex - 1].loopptr)) error_throw_legacy("No DO loop is in effect");
        nextstmt = dostack[doindex - 1].loopptr;
        line_after_jump();
        return;
    }
    // must be a normal CONTINUE
    checkend(cmdline);
    if(CurrentLinePtr) error_throw_legacy("Invalid in a program");
    if(ContinuePoint == NULL) error_throw_legacy("Cannot continue");
    // fixed in PicoMite 74f8f23
    // The program's ON ERROR IGNORE or SKIP, cleared at the prompt, goes on
    // with it.
    mmb_normal_error_state.skip = ContinueErrorSkip;
    mmb_normal_error_state.skip_depth = ContinueErrorSkipDepth;
    // fixed in PicoMite fabae0a
    // A break in a SUB: its locals, and its END SUB clears its level, not
    // level 0 (every variable).
    LocalIndex = ContinueLocalIndex;
    calls_are_over(false);
    nextstmt = ContinuePoint;
}
