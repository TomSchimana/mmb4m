/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_open.c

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

#include <sys/stat.h>

#include "../common/cstring.h"
#include "../common/error.h"
#include "../common/file_private.h"
#include "../common/gps.h"
#include "../common/keybuf.h"
#include "../common/mmb4l.h"
#include "../common/parse.h"
#include "../common/path.h"
#include "../common/printer.h"
#include "../common/serial.h"
#include "../common/streamio.h"
#include "../common/utility.h"
#include "../core/thread.h"
#include "../core/tokentbl.h"

/** OPEN "LPT1:[options]" [FOR OUTPUT] AS [#]fnbr, as in UKTailwind/PicoMite 722e6f6. */
static void cmd_open_printer(const char *name, char *arg) {
    thread_main_only();
    if (mmb_option_error_continue) error_clear_message();
    const int fnbr = parse_file_number(arg, false);
    ON_FAILURE_ERROR(fnbr == -1 ? kFileInvalidFileNumber : printer_open(name, fnbr));
}

/**
 * After OPEN "/dev/stdin" FOR INPUT the file alone reads the standard input: the
 * keyboard thread stops, and what it has read already comes first. Not in a
 * terminal, and not for a file of the shell on Linux, which is opened anew there.
 */
static void cmd_open_take_stdin(const char *filename, int fnbr) {
    if ((strcmp(filename, "/dev/stdin") != 0 && strcmp(filename, "/dev/fd/0") != 0) || keybuf_isatty()) return;
    FILE *f = file_table[fnbr].file_ptr;
#if !defined(__APPLE__)
    struct stat st;
    if (fstat(fileno(f), &st) == 0 && S_ISREG(st.st_mode)) return;
#endif
    char read_already[STRINGSIZE * 2];
    int n = keybuf_hand_over(read_already, sizeof(read_already));
    while (n > 0) {
        if (ungetc((unsigned char) read_already[--n], f) == EOF) ON_FAILURE_ERROR(kError);
    }
}

static void cmd_open_file(int argc, char **argv) {
    if (mmb_option_error_continue) error_clear_message();  // as parse_filename() does
    const char *name = getCstring(argv[0]);
    if (printer_is_name(name)) {
        if (cstring_casecmp(argv[2], "OUTPUT") != 0) error_throw_ex(kError, "LPT1: is for OUTPUT");
        cmd_open_printer(name, argv[4]);
        return;
    }
    char *filename = GetTempStrMemory();
    ON_FAILURE_ERROR(path_munge(name, filename, STRINGSIZE));

    const char *mode = NULL;
    if (cstring_casecmp(argv[2], "OUTPUT") == 0) {
        mode = "wb";  // binary mode so that we do not have lf to cr/lf
                      // translation
    } else if (cstring_casecmp(argv[2], "APPEND") == 0) {
        mode = "ab";  // binary mode is used in MMfopen()
    } else if (cstring_casecmp(argv[2], "INPUT") == 0) {
        mode = "rb";  // note binary mode
    } else if (cstring_casecmp(argv[2], "RANDOM") == 0) {
        mode = "x";  // a special mode for MMfopen()
    } else {
        ERROR_INVALID("file access mode");
    }

    MmResult result = kOk;
    int fnbr = parse_file_number(argv[4], false);
    if (fnbr == -1) {
        result = kFileInvalidFileNumber;
    } else {
        result = streamio_open(filename, mode, fnbr);
    }
    ON_FAILURE_ERROR(result);
    if (*mode == 'r') cmd_open_take_stdin(filename, fnbr);
}

static void cmd_open_gps(int argc, char **argv) {
    // A GPS receiver on a serial port, read by GPS(). The place after GPS was a time offset once.
    if (argc >= 5 && *argv[4] && *argv[4] != ',') error_throw_legacy("Time offset not allowed: use OPTION TIMEZONE");
    const bool monitor = argc == 7 ? getint(argv[6], 0, 1) : false;
    gps_open(getCstring(argv[0]), monitor);
}

static void cmd_open_serial(int argc, char **argv) {
    char *comspec = getCstring(argv[0]);
    if (printer_is_name(comspec)) {
        cmd_open_printer(comspec, argv[2]);
        return;
    }

    MmResult result = kOk;
    int fnbr = parse_file_number(argv[2], false);
    if (fnbr == -1) {
        result = kFileInvalidFileNumber;
    } else {
        result = serial_open(comspec, fnbr);
    }
    if (FAILED(result)) error_throw(result);
}

/**
 * OPEN fname$ FOR mode AS [#]fnbr
 * OPEN "LPT1:[options]" [FOR OUTPUT] AS [#]fnbr
 * OPEN comspec$ AS [#]fnbr
 * OPEN comspec$ AS GPS [, , monitor]
 */
void cmd_open(void) {
    const DelimType delim[] = { tokenFOR, tokenAS, ',', 0 };
    getargs(&cmdline, 7, delim);

    const FunctionToken arg1 = (argc > 1) ? tokentbl_peek(argv[1]) : INVALID_TOKEN;
    const FunctionToken arg3 = (argc == 5) ? tokentbl_peek(argv[3]) : INVALID_TOKEN;

    if (argc == 5 && arg1 == tokenFOR && arg3 == tokenAS) {
        cmd_open_file(argc, argv);
    } else if (argc > 2 && argc < 8 && arg1 == tokenAS && cstring_casecmp(argv[2], "GPS") == 0) {
        cmd_open_gps(argc, argv);
    } else if (argc == 3 && arg1 == tokenAS) {
        cmd_open_serial(argc, argv);
    } else {
        ERROR_SYNTAX;
    }
}
