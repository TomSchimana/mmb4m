/*-*****************************************************************************

MMBasic for Linux (MMB4L)

fun_gps.c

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

#include <string.h>

#include "../common/error.h"
#include "../common/gps.h"
#include "../common/mmb4l.h"

/** GPS(LATITUDE) and the others: what the receiver opened with OPEN ... AS GPS has said. */
void fun_gps(void) {
    const GpsData *gps = gps_data();
    if (!gps) error_throw_legacy("GPS not activated");
    const struct {
        const char *name;
        const double *number;
        const int *integer;
        const char *text;
    } items[] = {
        { "LATITUDE", &gps->latitude }, { "LONGITUDE", &gps->longitude }, { "SPEED", &gps->speed },
        { "TRACK", &gps->track }, { "ALTITUDE", &gps->altitude }, { "GEOID", &gps->geoid }, { "DOP", &gps->dop },
        { "SIDEREAL", &gps->sidereal }, { "JULIAN", &gps->julian },
        { "SATELLITES", NULL, &gps->satellites }, { "FIX", NULL, &gps->fix },
        { "TIME", NULL, NULL, gps->time }, { "DATE", NULL, NULL, gps->date },
    };
    if (checkstring(ep, "VALID")) {
        g_integer_rtn = gps->valid;
        g_rtn_type = T_INT;
        return;
    }
    for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); ++i) {
        if (!checkstring(ep, items[i].name)) continue;
        if (items[i].number) {
            g_float_rtn = *items[i].number;
            g_rtn_type = T_NBR;
        } else if (items[i].integer) {
            g_integer_rtn = *items[i].integer;
            g_rtn_type = T_INT;
        } else {
            g_string_rtn = GetTempStrMemory();
            strcpy(g_string_rtn, items[i].text);
            CtoM(g_string_rtn);
            g_rtn_type = T_STR;
        }
        return;
    }
    error_throw_legacy("Invalid command");
}
