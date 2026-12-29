/*-*****************************************************************************

MMBasic for Linux (MMB4L)

gps.c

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

// The sentences read are those the PicoMite and the CMM2 V8 read: GPRMC, GNRMC, GPGGA and GNGGA.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "display.h"
#include "error.h"
#include "file_private.h"
#include "gps.h"
#include "mmtime.h"
#include "serial.h"
#include "streamio.h"

#define MAX_FIELDS  24
#define SILENT_NS   2000000000LL  // without a sentence for this long GPS(VALID) is 0

double getJulianCenturies(int day, int month, int year, int hour, int minute, int second);  // cmd_astro.c
double getSiderealTime(int day, int month, int year, int hour, int minute, int second, double longitude);

static int port = 0;  // its file number, 0 for none
static bool monitoring;
static char line[128];
static size_t line_length;
static int64_t heard_ns;
static GpsData data;

static void forget(void) {
    memset(&data, 0, sizeof(data));
    strcpy(data.time, "00:00:00");
    strcpy(data.date, "00-00-2000");
    line_length = 0;
}

void gps_open(const char *comspec, bool monitor) {
    if (port) error_throw_legacy("GPS already open");
    int fnbr = MAXOPENFILES;  // from the last one on, as on the devices: #1 is the program's
    while (fnbr > 0 && file_table[fnbr].type != fet_closed) --fnbr;
    if (fnbr == 0) error_throw(kTooManyOpenFiles);
    ON_FAILURE_ERROR(serial_open(comspec, fnbr));
    forget();
    port = fnbr;
    monitoring = monitor;
    heard_ns = mmtime_now_ns();
}

void gps_close(void) {
    if (!port) error_throw(kFileNotOpen);
    ON_FAILURE_ERROR(streamio_close(port));
}

void gps_port_closed(int fnbr) {
    if (fnbr != port) return;
    port = 0;
    forget();
}

void gps_send(const char *sentence, int length) {
    char out[300];
    if (!port) error_throw_legacy("GPS not activated");
    if (length < 2 || length > 255 || sentence[0] != '$' || sentence[length - 1] != '*') {
        error_throw_legacy("GPS command must start with dollar and end with star");
    }
    int sum = 0;
    for (int i = 1; i < length - 1; ++i) sum ^= (unsigned char) sentence[i];
    const int n = snprintf(out, sizeof(out), "%.*s%02X\r\n", length, sentence, sum);
    (void) serial_write(port, out, (size_t) n);
}

const GpsData *gps_data(void) {
    return port ? &data : NULL;
}

/** "ddmm.mmmm" and "N" or "S", or "dddmm.mmmm" and "E" or "W", in degrees; 0 if the receiver does not know. */
static double degrees(const char *value, const char *side) {
    const double v = atof(value), whole = floor(v / 100.0);
    const double result = whole + (v - whole * 100.0) / 60.0;
    return *side == 'S' || *side == 'W' ? -result : result;
}

static void read_gga(char *const *f) {
    data.latitude = degrees(f[2], f[3]);
    data.longitude = degrees(f[4], f[5]);
    data.fix = atoi(f[6]);
    data.satellites = atoi(f[7]);
    data.dop = atof(f[8]);
    data.altitude = atof(f[9]);
    data.geoid = atof(f[11]);
}

static void read_rmc(char *const *f) {
    const bool valid = *f[2] == 'A';
    if (!valid) data.valid = false;
    if (!valid && *f[2] != 'V') return;
    data.latitude = degrees(f[3], f[4]);
    data.longitude = degrees(f[5], f[6]);
    data.speed = atof(f[7]);
    data.track = atof(f[8]);
    if (strlen(f[9]) != 6) return;  // the date comes later than the time after a cold start
    const int time = atoi(f[1]), date = atoi(f[9]);
    struct tm tm = { .tm_year = date % 100 + 100, .tm_mon = date / 100 % 100 - 1, .tm_mday = date / 10000,
                     .tm_hour = time / 10000, .tm_min = time / 100 % 100, .tm_sec = time % 100 };
    const int ut[6] = { tm.tm_mday, tm.tm_mon + 1, tm.tm_year + 1900, tm.tm_hour, tm.tm_min, tm.tm_sec };
    memcpy(data.ut, ut, sizeof(ut));
    const int64_t now_ns = SECONDS_TO_NANOSECONDS((int64_t) timegm(&tm));
    mmtime_date_string(now_ns, true, data.date);
    mmtime_time_string(now_ns, true, data.time);
    data.sidereal = getSiderealTime(ut[0], ut[1], ut[2], ut[3], ut[4], ut[5], data.longitude);
    data.julian = getJulianCenturies(ut[0], ut[1], ut[2], ut[3], ut[4], ut[5]);
    data.valid = valid;
}

static void read_sentence(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = '\0';
    if (monitoring) {
        display_puts(s);
        display_puts("\r\n");
    }
    char *start = strchr(s, '$'), *star = strrchr(s, '*');
    if (!start || !star || star < start || strlen(star) != 3) return;
    int sum = 0;
    for (const char *p = start + 1; p < star; ++p) sum ^= (unsigned char) *p;
    if (strtol(star + 1, NULL, 16) != sum) return;
    *star = '\0';

    char *fields[MAX_FIELDS];
    static char none[] = "";
    int count = 0;
    for (char *p = start; p && count < MAX_FIELDS; ) {
        fields[count++] = p;
        p = strchr(p, ',');
        if (p) *p++ = '\0';
    }
    while (count < MAX_FIELDS) fields[count++] = none;
    if (strcmp(fields[0], "$GPGGA") == 0 || strcmp(fields[0], "$GNGGA") == 0) read_gga(fields);
    if (strcmp(fields[0], "$GPRMC") == 0 || strcmp(fields[0], "$GNRMC") == 0) read_rmc(fields);
}

void gps_background(void) {
    if (!port) return;
    // background_tasks() has read the port already; serial_getc() would read it again for nothing.
    while (port && serial_rx_queue_size(port) > 0) {
        const int c = serial_getc(port);
        if (c == -1) break;
        if (line_length < sizeof(line) - 1) line[line_length++] = (char) c;
        if (c != '\n') continue;
        line[line_length] = '\0';
        line_length = 0;
        heard_ns = mmtime_now_ns();
        read_sentence(line);
    }
    if (data.valid && mmtime_now_ns() - heard_ns > SILENT_NS) data.valid = false;
}
