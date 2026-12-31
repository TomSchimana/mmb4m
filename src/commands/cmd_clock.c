/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_clock.c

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

#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../common/mmb4l.h"
#include "../common/error.h"
#include "../common/mmtime.h"
#include "../common/parse.h"
#include "../core/tokentbl.h"

// DATE$ = and TIME$ =, as on the PicoMite and the CMM2 V8, set the clock
// DATE$, TIME$ and NOW read. A board sets its own clock; here the host's is
// left alone and the clock MMBasic reads is moved instead, until MMBasic ends.

/** The expression after "= ", or a syntax error. */
static const char *clock_value(void) {
    const char *p = cmdline;
    skipspace(p);
    if (tokentbl_read(&p) != tokenEQUAL) ERROR_SYNTAX;
    skipspace(p);
    return p;
}

// The clock is nanoseconds since 1970 in 64 bits: it can show 1970 to 2261.
#define CLOCK_LAST_S  9214646399LL  // 2261-12-31 23:59:59 UTC

/**
 * Moves the clock so that it reads the local time in tm, at the start of its
 * second as a board does, or with keep_fraction where it is in the running
 * second; clock_ns is the reading tm was made from. Outside
 * what the clock can show, the error is 'invalid'.
 */
static void clock_set(struct tm *tm, int64_t clock_ns, bool keep_fraction, const char *invalid) {
    tm->tm_isdst = -1;
    errno = 0;
    const time_t wanted = mktime(tm);
    if ((wanted == (time_t) -1 && errno) || (int64_t) wanted < 0 || (int64_t) wanted > CLOCK_LAST_S) {
        error_throw_legacy(invalid);
    }
    const int64_t wanted_s = (int64_t) wanted;  // the macro takes one term
    const int64_t fraction_ns = keep_fraction ? clock_ns % SECONDS_TO_NANOSECONDS(1) : 0;
    mmtime_move_clock_ns(SECONDS_TO_NANOSECONDS(wanted_s) + fraction_ns - clock_ns);
}

static bool day_exists(int day, int month, int year) {
    static const int days[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    const bool leap = year % 400 == 0 || (year % 4 == 0 && year % 100 != 0);
    return day >= 1 && day <= days[month - 1] + (month == 2 && leap);
}

/** DATE$ = "dd-mm-yy[yy]" or "yyyy-mm-dd", with - or / between. */
void cmd_date(void) {
    const char *arg = getCstring(clock_value());
    const DelimType delim[] = { '-', '/', 0 };
    getargs(&arg, 5, delim);
    if (argc != 5) ERROR_SYNTAX;
    int dd = atoi(argv[0]);
    int mm = atoi(argv[2]);
    int yy = atoi(argv[4]);
    if (dd > 1000) {
        const int tmp = dd;
        dd = yy;
        yy = tmp;
    }
    if (yy >= 0 && yy < 100) yy += 2000;
    if (yy < 1900 || yy > 9999) error_throw_legacy("Year is not valid");
    if (mm < 1 || mm > 12) error_throw_legacy("Month is not valid");
    if (!day_exists(dd, mm, yy)) error_throw_legacy("Day is invalid");

    const int64_t clock_ns = mmtime_clock_ns();
    const time_t now = (time_t) NANOSECONDS_TO_SECONDS(clock_ns);
    struct tm tm = *localtime(&now);
    tm.tm_mday = dd;
    tm.tm_mon = mm - 1;
    tm.tm_year = yy - 1900;
    // fixed in CMM2 3e62082
    // A new date leaves the time alone, the fraction of the second included.
    clock_set(&tm, clock_ns, true, "Year is not valid");
}

/** TIME$ = "hh[:mm[:ss]]", or TIME$ = n to move the clock by n seconds. */
void cmd_time(void) {
    const char *p = clock_value();
    MMFLOAT f = 0;
    MMINTEGER i64 = 0;
    char *s = NULL;
    int t = T_NOTYPE;
    evaluate(p, &f, &i64, &s, &t, false);
    if (!(t & T_STR)) {
        const int64_t delta_s = (t & T_NBR) ? FloatToInt64(f) : i64;
        const int64_t clock_ns = mmtime_clock_ns();
        const int64_t now_s = NANOSECONDS_TO_SECONDS(clock_ns);
        if (delta_s < -now_s || delta_s > CLOCK_LAST_S - now_s) error_throw_legacy("Invalid time");
        const int64_t wanted_s = now_s + delta_s;  // from the start of its second, as above
        mmtime_move_clock_ns(SECONDS_TO_NANOSECONDS(wanted_s) - clock_ns);
        return;
    }
    char *text = GetTempStrMemory();
    Mstrcpy(text, s);
    const char *arg = MtoC(text);
    const DelimType delim[] = { ':', 0 };
    getargs(&arg, 5, delim);
    if (argc % 2 == 0) ERROR_SYNTAX;
    const int h = atoi(argv[0]);
    const int m = argc >= 3 ? atoi(argv[2]) : 0;
    const int sec = argc == 5 ? atoi(argv[4]) : 0;
    if (h < 0 || h > 23 || m < 0 || m > 59 || sec < 0 || sec > 59) error_throw_legacy("Invalid time");

    const int64_t clock_ns = mmtime_clock_ns();
    const time_t now = (time_t) NANOSECONDS_TO_SECONDS(clock_ns);
    struct tm tm = *localtime(&now);
    tm.tm_hour = h;
    tm.tm_min = m;
    tm.tm_sec = sec;
    clock_set(&tm, clock_ns, false, "Invalid time");
}

/** Two digits at p, or -1. */
static int two_digits(const char *p) {
    return isdigit((unsigned char) p[0]) && isdigit((unsigned char) p[1])
            ? (p[0] - '0') * 10 + p[1] - '0' : -1;
}

/** RTC SETTIME "dd/mm/yy[yy] hh:mm[:ss]", or year, month, day, hour, minute, second. */
static void rtc_settime(const char *p) {
    int year, month, day, hour, minute, second = 0;
    getargs(&p, 11, DELIM_COMMA);
    if (argc == 1) {
        const char *s = getCstring(argv[0]);
        const size_t length = strlen(s);
        // Where the time starts tells a year of two digits from one of four.
        const size_t hh = length >= 16 && s[13] == ':' ? 11 : 9;
        if (length < hh + 5 || (s[2] != '/' && s[2] != '-') || s[hh + 2] != ':') {
            error_throw_legacy("Date/time format");
        }
        day = two_digits(s);
        month = two_digits(s + 3);
        year = two_digits(s + hh - 3);
        hour = two_digits(s + hh);
        minute = two_digits(s + hh + 3);
        if (s[hh + 5] == ':') second = two_digits(s + hh + 6);
    } else {
        if (argc != 11) ERROR_ARGUMENT_COUNT;
        year = getint(argv[0], 0, 2099) % 100;
        month = getint(argv[2], 1, 12);
        day = getint(argv[4], 1, 31);
        hour = getint(argv[6], 0, 23);
        minute = getint(argv[8], 0, 59);
        second = getint(argv[10], 0, 59);
    }
    if (year < 0 || month < 1 || month > 12 || !day_exists(day, month, year + 2000) || hour < 0 || hour > 23
            || minute < 0 || minute > 59 || second < 0 || second > 59) {
        error_throw_legacy("Date/time format");
    }
    struct tm tm = { .tm_year = year + 100, .tm_mon = month - 1, .tm_mday = day,
                     .tm_hour = hour, .tm_min = minute, .tm_sec = second };
    clock_set(&tm, mmtime_clock_ns(), false, "Invalid time");
    mmtime_rtc_store();
}

// RTC, the PicoMite's clock chip: here it is the computer's clock. SETTIME
// leaves that one alone, as DATE$ = does, and is kept until MMBasic ends. The
// chip's registers (GETREG, SETREG) do not exist here.
void cmd_rtc(void) {
    const char *p;
    if ((p = checkstring(cmdline, "GETTIME"))) {
        if (!parse_is_end(p)) ERROR_SYNTAX;
        mmtime_rtc_load();
    } else if ((p = checkstring(cmdline, "SETTIME"))) {
        rtc_settime(p);
    } else {
        ERROR_NOT_SUPPORTED_ON_PLATFORM;
    }
}
