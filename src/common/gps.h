/*-*****************************************************************************

MMBasic for Linux (MMB4L)

gps.h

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

#if !defined(MMB4L_GPS_H)
#define MMB4L_GPS_H

#include <stdbool.h>

/** A GPS receiver on a serial port: OPEN ... AS GPS, GPS(), STAR. */

typedef struct {
    double latitude, longitude;  // degrees, negative for South and West
    double speed, track;         // knots, degrees
    double altitude, geoid;      // metres
    double dop;
    double sidereal, julian;     // hours, centuries since J2000.0
    int satellites, fix;
    int ut[6];                   // day, month, year, hour, minute, second in UTC
    char time[16], date[16];     // the same as local time, as TIME$ and DATE$ give it
    bool valid;
} GpsData;

/** Opens the serial port; the statement ends with an error if that fails. */
void gps_open(const char *comspec, bool monitor);

void gps_close(void);

/** For serial_close(): the port may be the receiver's. */
void gps_port_closed(int fnbr);

/** Sends a sentence that begins with $ and ends with *, with its checksum. */
void gps_send(const char *sentence, int length);

/** What the receiver has said, or NULL if none is open. */
const GpsData *gps_data(void);

/** For background_tasks(): reads the sentences that have come. */
void gps_background(void);

#endif
