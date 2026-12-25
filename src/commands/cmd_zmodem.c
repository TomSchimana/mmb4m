/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_zmodem.c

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

#include <stdio.h>
#include <string.h>

#include "../common/display.h"
#include "../common/error.h"
#include "../common/mmb4l.h"
#include "../common/parse.h"
#include "../common/program.h"
#include "../common/utility.h"
#include "../common/zmodem.h"
#include "../core/thread.h"

// ZMODEM SEND [file$]
// ZMODEM RECEIVE [file$]
// Without a name SEND sends the current program's file and RECEIVE takes any
// number of files into the current directory.
void cmd_zmodem(void) {
    thread_main_only();
    const char *p;
    bool send = false;
    if ((p = checkstring(cmdline, "SEND")) || (p = checkstring(cmdline, "S"))) {
        send = true;
    } else if (!(p = checkstring(cmdline, "RECEIVE")) && !(p = checkstring(cmdline, "R"))) {
        ERROR_SYNTAX;
    }

    char *filename = GetTempStrMemory();
    skipspace(p);
    if (*p && *p != '\'') {
        ON_FAILURE_ERROR(parse_filename(p, filename, STRINGSIZE));
    } else {
        if (CurrentLinePtr) ERROR_INVALID_IN_PROGRAM;
        if (!send) {
            strcpy(filename, "*");
        } else if (*CurrentFile) {
            strcpy(filename, CurrentFile);
        } else {
            error_throw_ex(kError, "No current program");
        }
    }

    ZModemResult *result = (ZModemResult *) GetTempMemory(sizeof(ZModemResult));
    if (!zmodem_transfer(send, filename, result)) {
        if (result->batch && result->files) {
            // The files before it are complete.
            char *msg = GetTempStrMemory();
            snprintf(msg, STRINGSIZE, "%.128s (files received: %d)", result->error, result->files);
            error_throw_ex(kError, "$", msg);
        }
        error_throw_ex(kError, "$", result->error);
    }

    char *msg = GetTempMemory(2 * STRINGSIZE);
    if (!result->files) {
        snprintf(msg, 2 * STRINGSIZE, "%s: %s\r\n",
                send ? "Not wanted by the receiver" : "Nothing received", result->name);
    } else if (result->files > 1) {
        snprintf(msg, 2 * STRINGSIZE, "%s %d files, %u bytes\r\n", send ? "Sent" : "Received",
                result->files, result->bytes);
    } else {
        snprintf(msg, 2 * STRINGSIZE, "%s %s, %u bytes\r\n", send ? "Sent" : "Received",
                result->name, result->bytes);
    }
    display_puts(msg);
}
