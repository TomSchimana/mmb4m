/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_print.c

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
   be displayed on the console at startup (additional copyright messages may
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

#include "../common/error.h"
#include "../common/logger.h"
#include "../common/display.h"
#include "../common/gps.h"
#include "../common/mmb4l.h"
#include "../common/parse.h"
#include "../common/streamio.h"

void cmd_print(void) {
    // LOG_FN_ENTRY("cmdline=\"%s\"", cmdline);

    int i, fnbr;
    bool docrlf = true;                                             // this is used to suppress the cr/lf if needed

    const DelimType delim[] = { ';', ',', 0 };
    getargs(&cmdline, (MAX_ARG_COUNT * 2) - 1, delim);              // this is a macro and must be the first executable stmt

    if (argc > 0 && *argv[0] == '#') {
        // PRINT #GPS: a command to the receiver opened with OPEN ... AS GPS.
        const char *g = checkstring(argv[0] + 1, "GPS");
        if (g && parse_is_end(g)) {
            if (!gps_data()) error_throw_legacy("GPS not activated");
            MMFLOAT f;
            MMINTEGER i64;
            char *s = NULL;
            int t = T_NOTYPE;
            if (argc == 3) (void) evaluate(argv[2], &f, &i64, &s, &t, true);
            if (!(t & T_STR)) error_throw_legacy("Only a single string parameter allowed");
            gps_send(s + 1, (unsigned char) *s);
            return;
        }
        // First argument is a file number.
        fnbr = parse_file_number(argv[0], true);
        if (fnbr == -1) {
            error_throw(kFileInvalidFileNumber);
            return;
        }
        // Set the next argument to be looked at.
        i = 1;
        if (argc >= 2 && *argv[1] == ',') i = 2;
    } else {
        // Use standard output.
        fnbr = 0;
        i = 0;
    }

    // fixed in PicoMite 753ace5
    // TAB() in the items counts from the column of what is printed to. It is
    // set again for each item: a FUNCTION called by an item may PRINT, or end
    // in an error that verror() answers by setting it to 0.
    const int outer_fnbr = streamio_print_fnbr;
    const int outer_mode = display_print_mode(0);
    // fixed in CMM2V1.5 f429d9e
    // What an @( is for goes there, though a FUNCTION behind it has printed elsewhere.
    const DisplayAt outer_at = display_at;
    DisplayAt at = { 0 };
    display_at.set = false;

    for (; i < argc; i++) {                                         // step through the arguments
        if (*argv[i] == ',') {
            streamio_write(fnbr, "\t", 1);                          // print a tab for a comma
            docrlf = false;                                         // a trailing comma should suppress CR/LF
        }
        else if (*argv[i] == ';') {
            docrlf = false;                                         // other than suppress cr/lf do nothing for a semicolon
        }
        else {                                                      // we have a normal expression
            const char *p = argv[i];
            streamio_print_fnbr = fnbr;
            while (*p) {
                int t = T_NOTYPE;
                MMFLOAT f = 0.0;
                MMINTEGER i64 = 0;
                char *s = NULL;

                if (at.set) ON_FAILURE_ERROR(display_get_cursor_pos(true, &at.x, &at.y));
                p = evaluate(p, &f, &i64, &s, &t, true);            // get the value and type of the argument
                if (display_at.set) {
                    at = display_at;
                    display_at.set = false;
                }
                if (at.set) {
                    int x, y;
                    ON_FAILURE_ERROR(display_get_cursor_pos(true, &x, &y));
                    if (x != at.x || y != at.y) ON_FAILURE_ERROR(display_set_cursor_pos(true, at.x, at.y));
                }
                if (t & T_NBR) {
                    *inpbuf = ' ';                                  // preload a space
                    FloatToStr(inpbuf + ((f >= 0) ? 1:0), f, 0, STR_AUTO_PRECISION, ' '); // if positive output a space instead of the sign
                    s = CtoM(inpbuf);                               // convert to a MMBasic string
                } else if (t & T_INT) {
                    *inpbuf = ' ';                                  // preload a space
                    IntToStr(inpbuf + ((i64 >= 0) ? 1:0), i64, 10); // if positive output a space instead of the sign
                    s = CtoM(inpbuf);                               // convert to a MMBasic string
                } else if (t & T_STR) {
                    // Do nothing, 's' is already the MMBasic string we wish to output.
                } else {
                    ON_FAILURE_ERROR(INTERNAL_FAULT_EX("invalid type: %d", t));
                }

                streamio_write(fnbr, s + 1, (size_t) s[0]);
            }
            docrlf = true;
        }
    }

    if (docrlf) {                                                   // print the terminating cr/lf unless it has been suppressed
        if (fnbr == 0) ON_FAILURE_ERROR(display_puts("\r\n"));
        else streamio_write(fnbr, "\r\n", 2);
    }
    ON_FAILURE_ERROR(streamio_flush(fnbr));
    display_print_mode(outer_mode);
    display_at = outer_at;
    // A PRINT inside a FUNCTION called by another PRINT hands that one's target back.
    streamio_print_fnbr = outer_fnbr;

    RETURN_VOID();
}
