/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_astro.c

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

// ASTRO, LOCATION and SLEW: version 8's astronomy (Geoff Graham and Peter Mather, the PicoMite's
// io/GPS.c, here as the CMM2 V8's Src/Astro.c has it). STAR takes its place and time from the GPS
// receiver opened with OPEN ... AS GPS.

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "../common/error.h"
#include "../common/gps.h"
#include "../common/mmb4l.h"
#include "../common/utility.h"
#include "../core/funtbl.h"
#include "../core/tokentbl.h"
#include "../core/vartbl.h"

int locateday = 0;
int locatemonth = 0;
int locateyear = 0;
int locatehour = 0;
int locateminute = 0;
int locatesecond = 0;
MMFLOAT locatelatitude = 0;
MMFLOAT locatelongitude = 0;
int locatevalid = 0;

// Enumeration for celestial bodies
enum CelestialBody
{
  BODY_MOON = 0,
  BODY_MERCURY = 1,
  BODY_VENUS = 2,
  BODY_MARS = 3,
  BODY_JUPITER = 4,
  BODY_SATURN = 5,
  BODY_URANUS = 6,
  BODY_NEPTUNE = 7,
  BODY_SUN = 8
};

typedef struct
{
  const char *name;
  double ra_deg;  // J2000 Right Ascension (degrees)
  double dec_deg; // J2000 Declination (degrees)
  double pm_ra;   // Proper motion in RA (arcsec/year)
  double pm_dec;  // Proper motion in Dec (arcsec/year)
} Star;

const Star starCatalog[] = {
    {"Achernar", 24.428000, -57.236750, 0.09774, -0.04008},        // HIP 7588"
    {"Acrux", 186.650000, -63.099000, -0.03500, -0.01400},         // HIP 60718"
    {"Alcyone", 56.871250, +24.106111, 0.01900, -0.04500},         // HIP 17702"
    {"Aldebaran", 68.980162, +16.509301, 0.06278, -0.18894},       // HIP 21421"
    {"Algenib", 0.139167, +15.183333, 0.00200, -0.00300},          // HIP 1067"
    {"Algieba", 154.993333, +23.750000, -0.24800, -0.05000},       // HIP 50583"
    {"Algol", 47.042083, +40.955556, 0.00200, -0.00300},           // HIP 14576"
    {"Alhajoth", 14.177500, +60.716667, 0.00200, -0.00300},        // HIP 12390"
    {"Alhena", 116.313333, +14.195000, -0.07100, -0.02000},        // HIP 31681"
    {"Almaak", 2.065000, +42.329000, 0.00400, -0.00200},           // HIP 9640"
    {"Alnair", 332.058333, -46.960000, 0.01000, -0.01200},         // HIP 109268"
    {"Alnilam", 84.053389, -1.201917, -0.00100, -0.00200},         // HIP 26311"
    {"Alnitak", 85.189000, -1.942000, -0.00300, -0.00200},         // HIP 26727"
    {"Alphard", 141.896389, -24.374167, -0.02400, 0.00600},        // HIP 46390"
    {"Alpheratz", 2.096389, +29.090556, -0.13600, -0.05000},       // HIP 677"
    {"Alpherg", 23.079167, +15.205000, 0.02500, -0.01000},         // HIP 11767"
    {"Alrescha", 30.511667, +2.763333, 0.13500, -0.05000},         // HIP 8833"
    {"Alsephina", 114.828333, -30.360000, -0.01800, -0.01000},     // HIP 31592"
    {"Alshain", 296.565000, +6.425000, 0.53600, 0.38500},          // HIP 94779"
    {"Altair", 297.695827, +8.868322, 0.53682, 0.38554},           // HIP 97649"
    {"Aludra", 97.962083, -29.247500, -0.00400, -0.00200},         // HIP 30324"
    {"Andromeda Galaxy", 10.684708, 41.269167, 0.0, 0.0},          //"
    {"Antares", 247.351915, -26.432002, -0.01016, -0.02321},       // HIP 80763"
    {"Arcturus", 213.915300, +19.182410, -1.09345, -2.00094},      // HIP 69673"
    {"Aspidiske", 122.383333, -47.336667, -0.01200, -0.00600},     // HIP 39953"
    {"Bellatrix", 81.282000, +6.350000, -0.00800, -0.01300},       // HIP 25336"
    {"Betelgeuse", 88.792939, +7.407064, 0.02495, 0.00956},        // HIP 27989"
    {"Bodes Galaxy", 148.888750, 69.064444, 0.0, 0.0},             //"
    {"Canopus", 95.987875, -52.695718, 0.01993, 0.02324},          // HIP 30438"
    {"Capella", 79.172327, +45.997991, 0.07552, -0.42713},         // HIP 24608"
    {"Caph", 2.294167, +59.149444, 0.00300, -0.00200},             // HIP 746"
    {"Castor", 113.650000, +31.888333, -0.19100, -0.04500},        // HIP 36850"
    {"Cigar Galaxy", 149.062500, 69.679722, 0.0, 0.0},             //"
    {"Deneb", 310.357979, +45.280338, 0.00146, 0.00129},           // HIP 102098"
    {"Denebola", 177.264167, +14.572056, -0.49700, -0.11400},      // HIP 57632"
    {"Dubhe", 165.460000, +61.751000, -0.13500, -0.03500},         // HIP 54061"
    {"Elnath", 81.572917, +28.607500, -0.00400, -0.00900},         // HIP 25428"
    {"Eltanin", 269.151667, +51.488889, -0.00900, -0.02200},       // HIP 87833"
    {"Enif", 333.375000, +9.875000, 0.00400, -0.00300},            // HIP 107315"
    {"Fomalhaut", 344.412750, -29.622236, 0.32995, -0.16467},      // HIP 113368"
    {"Gacrux", 187.791667, -56.363056, -0.04000, -0.01400},        // HIP 61084"
    {"Hadar", 210.955000, -60.373000, -0.03300, -0.01400},         // HIP 68702"
    {"Homam", 326.046667, +9.875000, 0.00300, -0.00200},           // HIP 106481"
    {"Kaus Australis", 283.816667, -34.374167, 0.01300, -0.02500}, // HIP 90185"
    {"Kochab", 222.676667, +74.155000, -0.01700, -0.01100},        // HIP 85670"
    {"Kornephoros", 245.997500, +21.489444, -0.00900, -0.00600},   // HIP 80816"
    {"Large Magellanic Cloud", 80.891667, -69.756111, 0.0, 0.0},   //"
    {"Lesath", 263.733333, -37.103333, -0.00200, -0.00100},        // HIP 85927"
    {"Markab", 346.190000, +15.205000, 0.02500, -0.01000},         // HIP 113963"
    {"Menkalinan", 90.983333, +44.947500, -0.00400, -0.00900},     // HIP 28360"
    {"Mimosa", 191.930000, -59.688000, -0.03695, -0.01342},        // HIP 62434"
    {"Mintaka", 83.001667, -0.299167, -0.00200, -0.00300},         // HIP 25930"
    {"Mirfak", 51.080833, +49.861111, 0.02500, -0.02700},          // HIP 15863"
    {"Nunki", 283.816667, -26.296111, 0.01300, -0.02500},          // HIP 92855"
    {"Peacock", 311.918333, -60.282222, 0.01300, -0.01000},        // HIP 100751"
    {"Polaris", 37.954560, +89.264109, 0.19893, -0.01560},         // HIP 11767"
    {"Pollux", 116.329000, +28.026200, -0.62655, -0.04595},        // HIP 37826"
    {"Procyon", 114.825493, +5.224993, -0.71459, -1.03677},        // HIP 37279"
    {"Rasalgethi", 259.056667, +14.390000, -0.00900, -0.00600},    // HIP 84345"
    {"Rasalhague", 263.733333, +12.560000, -0.13700, -0.23400},    // HIP 84893"
    {"Regulus", 152.093333, +11.967222, -0.24993, 0.05027},        // HIP 49669"
    {"Rigel", 78.634467, -8.201639, 0.00187, 0.00056},             // HIP 24436"
    {"Rigil Kent", 219.902058, -60.835153, -3.67925, 0.48184},     // HIP 71683"
    {"Ruchbah", 10.126667, +60.235000, 0.00200, -0.00300},         // HIP 4427"
    {"Sabik", 250.321667, -15.757222, -0.00800, -0.00400},         // HIP 81266"
    {"Sadalmelik", 322.493333, -0.010000, 0.00200, -0.00300},      // HIP 109074"
    {"Sadalsuud", 330.790000, -0.319000, 0.00300, -0.00200},       // HIP 110960"
    {"Sadr", 305.557083, +40.256667, -0.00200, -0.00300},          // HIP 100453"
    {"Saiph", 86.939167, -9.669722, 0.00400, -0.00200},            // HIP 26207"
    {"Scheat", 345.940000, +28.080000, 0.02500, -0.01000},         // HIP 113881"
    {"Shaula", 263.402083, -37.104167, -0.00200, -0.00100},        // HIP 85927"
    {"Shedir", 10.127500, +56.537222, 0.00200, -0.00300},          // HIP 3179"
    {"Sirius", 101.287155, -16.716116, -0.54601, -1.22307},        // HIP 32349"
    {"Small Magellanic Cloud", 13.158333, -72.800278, 0.0, 0.0},   //"
    {"Sombrero Galaxy", 189.997917, -11.622778, 0.0, 0.0},         //"
    {"Spica", 201.298247, -11.161322, -0.04235, -0.03173},         // HIP 65474"
    {"Suhail", 131.175000, -42.654167, -0.01000, -0.00500},        // HIP 42312"
    {"Tarazed", 297.042000, +10.613000, 0.53600, 0.38500},         // HIP 94779"
    {"Triangulum Galaxy", 23.462083, 30.659722, 0.0, 0.0},         //"
    {"Vega", 279.234734, +38.783688, 0.20094, 0.28623},            // HIP 91262"
    {"Whirlpool Galaxy", 202.479167, 47.195278, 0.0, 0.0},         //"
    {"Zubenelgenubi", 229.251667, -16.202500, -0.01000, -0.00500}, // HIP 72622"
    {"Zubeneschamali", 233.671667, -9.382500, -0.01200, -0.00600}, // HIP 73473"
};

// Structure for celestial coordinates
struct s_RADec
{
  MMFLOAT RA;  // Right Ascension in hours (0-24)
  MMFLOAT Dec; // Declination in degrees (-90 to +90)
};
MMFLOAT getJulianCenturies(int day, int month, int year, int hour, int minute, int second);
MMFLOAT getSiderealTime(int day, int month, int year, int hour, int minute, int second, MMFLOAT longitude);
struct s_RADec getCelestialPosition(enum CelestialBody body, MMFLOAT T, MMFLOAT latitude, MMFLOAT sidereal);
struct s_RADec applyProperMotionAndPrecession(MMFLOAT ra0, MMFLOAT dec0, MMFLOAT pm_ra, MMFLOAT pm_dec, MMFLOAT T);
void localRA(struct s_RADec star, MMFLOAT *altitude, MMFLOAT *azimuth, MMFLOAT latitude, MMFLOAT sidereal);

/**
 * @brief Calculate Local Sidereal Time
 *
 * Calculates the Local Sidereal Time for a given date, time, and longitude.
 * Uses optimized GMST polynomial calculation.
 *
 * @param day Day of month (1-31)
 * @param month Month (1-12)
 * @param year Full year (e.g., 2025)
 * @param hour Hour (0-23) UTC
 * @param minute Minute (0-59)
 * @param second Second (0-59)
 * @param longitude Observer's longitude in degrees (positive East)
 * @return Local Sidereal Time in hours (0-24)
 */
MMFLOAT getSiderealTime(int day, int month, int year, int hour, int minute, int second, MMFLOAT longitude)
{
  // Simplified Julian Day calculation from date
  int a = (14 - month) / 12;
  int y = year + 4800 - a;
  int m = month + 12 * a - 3;
  int jdn = day + (153 * m + 2) / 5 + 365 * y + y / 4 - y / 100 + y / 400 - 32045;

  // Days since J2000.0 (2000 Jan 1 12h UT = JD 2451545.0)
  // Time fraction: combine all time components in one calculation
  MMFLOAT d = (MMFLOAT)(jdn - 2451545) + (hour - 12.0 + minute * 0.0166666667 + second * 0.000277777778) * 0.0416666667;

  // GMST in degrees, simplified polynomial (combine T calculation inline)
  MMFLOAT T = d * 0.0000273791; // d / 36525
  MMFLOAT gmst = 280.46061837 + 360.98564736629 * d + T * T * (0.000387933 - T * 0.0000000258);

  // Add longitude and normalize to 0-360 in one step
  gmst += longitude;
  gmst -= (int)(gmst * 0.00277777778) * 360.0; // Fast modulo for positive values
  if (gmst < 0.0)
    gmst += 360.0;

  // Convert to hours (0-24)
  return gmst * 0.06666666667;
}

/**
 * @brief Calculate altitude and azimuth of a celestial object from equatorial coordinates
 *
 * Converts Right Ascension and Declination to Altitude and Azimuth based on
 * observer's location (from GPS) and local sidereal time.
 *
 * @param star Structure containing RA (hours) and Dec (degrees) of the celestial object
 * @param altitude Pointer to store calculated altitude in degrees (-90 to +90)
 * @param azimuth Pointer to store calculated azimuth in degrees (0-360, North=0, East=90)
 */
void localRA(struct s_RADec star, MMFLOAT *altitude, MMFLOAT *azimuth, MMFLOAT latitude, MMFLOAT sidereal)
{
  // Constants
  const MMFLOAT DEG2RAD = M_PI / 180.0;
  const MMFLOAT RAD2DEG = 180.0 / M_PI;

  // Observer's latitude in radians
  MMFLOAT lat = latitude * DEG2RAD;

  // Object's declination in radians
  MMFLOAT dec = star.Dec * DEG2RAD;

  // Hour Angle = Local Sidereal Time - Right Ascension (in hours)
  // Then convert to degrees (* 15) and radians
  MMFLOAT HA_hours = sidereal - star.RA;
  MMFLOAT HA = HA_hours * 15.0 * DEG2RAD;

  // Precompute trig values
  MMFLOAT sin_lat = sin(lat);
  MMFLOAT cos_lat = cos(lat);
  MMFLOAT sin_dec = sin(dec);
  MMFLOAT cos_dec = cos(dec);
  MMFLOAT sin_HA = sin(HA);
  MMFLOAT cos_HA = cos(HA);

  // Calculate altitude using standard formula
  // sin(alt) = sin(lat)*sin(dec) + cos(lat)*cos(dec)*cos(HA)
  MMFLOAT sin_alt = sin_lat * sin_dec + cos_lat * cos_dec * cos_HA;
  MMFLOAT alt = asin(sin_alt);

  // Calculate azimuth using standard formula (North=0, East=90 convention)
  // tan(Az) = sin(HA) / (cos(HA)*sin(lat) - tan(dec)*cos(lat))
  // Use atan2 for proper quadrant: Az = atan2(sin(HA), cos(HA)*sin(lat) - tan(dec)*cos(lat))
  // Then add 180° to convert from South=0 to North=0 convention
  MMFLOAT az_x = cos_HA * sin_lat - (sin_dec / cos_dec) * cos_lat;
  MMFLOAT az_y = sin_HA;
  MMFLOAT az = atan2(az_y, az_x) + M_PI; // Add 180° to get North=0

  // Convert to degrees
  *altitude = alt * RAD2DEG;
  *azimuth = az * RAD2DEG;

  // Apply atmospheric refraction correction (Meeus Chapter 16)
  // Standard atmosphere: P=1013.25 hPa, T=15°C
  if (*altitude > -1.0)
  {
    // R = 1.02 / tan(h + 10.3/(h + 5.11)) in arcminutes
    // With pressure/temperature correction factor: (P/1010) * (283/(273+T))
    // For P=1013.25, T=15: factor = (1013.25/1010) * (283/288) = 1.0032 * 0.9826 = 0.986
    MMFLOAT h = *altitude;
    MMFLOAT R = 1.02 / tan((h + 10.3 / (h + 5.11)) * DEG2RAD);
    R *= 0.986;            // Pressure/temperature correction for standard atmosphere
    *altitude += R / 60.0; // Convert arcminutes to degrees
  }

  // Normalize azimuth to 0-360 range
  while (*azimuth >= 360.0)
    *azimuth -= 360.0;
  while (*azimuth < 0.0)
    *azimuth += 360.0;
}

/**
 * @brief Calculate celestial body position using Meeus analytical series
 *
 * Calculates apparent Right Ascension and Declination for Moon and planets.
 * For the Moon: includes topocentric parallax correction.
 * For planets: uses simplified VSOP87-based elements with perturbations.
 * Accuracy: Moon 1-2', planets 2-5' arcminutes.
 *
 * @param body Celestial body to calculate (BODY_MOON, BODY_MERCURY, etc.)
 * @return Structure containing apparent/topocentric RA (hours) and Dec (degrees)
 */
/**
 * @brief Calculate celestial body position using Meeus analytical series
 *
 * Calculates apparent Right Ascension and Declination for Moon and planets.
 * For the Moon: includes topocentric parallax correction.
 * For planets: uses simplified VSOP87-based elements with perturbations.
 * Accuracy: Moon 1-2', planets 2-5' arcminutes.
 *
 * @param body Celestial body to calculate (BODY_MOON, BODY_MERCURY, etc.)
 * @return Structure containing apparent/topocentric RA (hours) and Dec (degrees)
 */
struct s_RADec getCelestialPosition(enum CelestialBody body, MMFLOAT T, MMFLOAT latitude, MMFLOAT sidereal)
{
  struct s_RADec celestial;

  // ---------------- PLANETS ----------------
  if (body != BODY_MOON)
  {
    MMFLOAT L, a, e, i, Omega, w;
    switch (body)
    {
    case BODY_MERCURY:
      L = 252.250906 + 149472.6746358 * T;
      a = 0.38709893;
      e = 0.20563069 + 0.00002527 * T;
      i = 7.00487 - 0.00000178 * T;
      Omega = 48.33167 - 0.12214 * T;
      w = 77.45645 + 0.15940 * T;
      break;
    case BODY_VENUS:
      L = 181.979801 + 58517.8156760 * T;
      a = 0.72333199;
      e = 0.00677323 - 0.00004938 * T;
      i = 3.39471 - 0.00000030 * T;
      Omega = 76.68069 - 0.27274 * T;
      w = 131.53298 + 0.00493 * T;
      break;
    case BODY_MARS:
      L = 355.433000 + 19139.8585209 * T;
      a = 1.52366231;
      e = 0.09341233 + 0.00011902 * T;
      i = 1.85061 - 0.00000608 * T;
      Omega = 49.57854 - 0.29257 * T;
      w = 336.04084 + 0.44441 * T;
      break;
    case BODY_JUPITER:
      L = 34.351519 + 3033.6272590 * T;
      a = 5.20336301;
      e = 0.04839266 - 0.00012880 * T;
      i = 1.30530 - 0.00000155 * T;
      Omega = 100.55615 + 0.19873 * T;
      w = 14.75385 + 0.21252 * T;
      break;
    case BODY_SATURN:
      L = 50.077444 + 1213.8664925 * T;
      a = 9.53707032;
      e = 0.05415060 - 0.00034647 * T;
      i = 2.48446 + 0.00000437 * T;
      Omega = 113.71504 - 0.25638 * T;
      w = 92.43194 + 0.54180 * T;
      break;
    case BODY_URANUS:
      L = 314.055005 + 428.8199667 * T;
      a = 19.19126393;
      e = 0.04716771 - 0.00001253 * T;
      i = 0.76986 - 0.00000219 * T;
      Omega = 74.22988 + 0.04204 * T;
      w = 170.96424 + 0.09266 * T;
      break;
    case BODY_NEPTUNE:
      L = 304.348665 + 218.8756617 * T;
      a = 30.06896348;
      e = 0.00858587 + 0.00000251 * T;
      i = 1.76917 - 0.00000093 * T;
      Omega = 131.72169 - 0.00606 * T;
      w = 44.97135 - 0.00711 * T;
      break;
    case BODY_SUN:
    {
      // Sun's geocentric position is computed from Earth's heliocentric position
      // Using simplified solar coordinates from Meeus Chapter 25
      MMFLOAT L0_sun = 280.46646 + 36000.76983 * T + 0.0003032 * T * T;
      MMFLOAT M_sun = 357.52911 + 35999.05029 * T - 0.0001537 * T * T;
      L0_sun = fmod(L0_sun, 360.0);
      if (L0_sun < 0.0)
        L0_sun += 360.0;
      M_sun = fmod(M_sun, 360.0);
      if (M_sun < 0.0)
        M_sun += 360.0;

      MMFLOAT M_sun_rad = M_sun * M_PI / 180.0;

      // Equation of center
      MMFLOAT C = (1.9146000 - 0.004817 * T - 0.000014 * T * T) * sin(M_sun_rad) + (0.019993 - 0.000101 * T) * sin(2.0 * M_sun_rad) + 0.00029 * sin(3.0 * M_sun_rad);

      // Sun's true longitude
      MMFLOAT sun_lon = L0_sun + C;

      // Apparent longitude (add nutation and aberration)
      MMFLOAT Omega_sun = 125.04 - 1934.136 * T;
      MMFLOAT sun_lon_app = sun_lon - 0.00569 - 0.00478 * sin(Omega_sun * M_PI / 180.0);

      // Obliquity of ecliptic
      MMFLOAT eps0 = 23.439291 - 0.0130042 * T;
      MMFLOAT eps_corr = eps0 + 0.00256 * cos(Omega_sun * M_PI / 180.0);

      MMFLOAT sun_lon_rad = sun_lon_app * M_PI / 180.0;
      MMFLOAT eps_rad = eps_corr * M_PI / 180.0;

      // Convert to equatorial coordinates (Sun is on ecliptic, so beta = 0)
      MMFLOAT ra_rad = atan2(cos(eps_rad) * sin(sun_lon_rad), cos(sun_lon_rad));
      MMFLOAT dec_rad = asin(sin(eps_rad) * sin(sun_lon_rad));

      celestial.RA = fmod(ra_rad * 12.0 / M_PI + 24.0, 24.0);
      celestial.Dec = dec_rad * 180.0 / M_PI;

      return celestial;
    }
    default:
      celestial.RA = 0.0;
      celestial.Dec = 0.0;
      return celestial;
    }

    // Mean anomaly
    MMFLOAT M = fmod(L - w, 360.0);
    if (M < 0.0)
      M += 360.0;
    MMFLOAT M_rad = M * M_PI / 180.0;

    // Solve Kepler’s equation
    MMFLOAT E = M_rad;
    for (int iter = 0; iter < 5; iter++)
      E -= (E - e * sin(E) - M_rad) / (1.0 - e * cos(E));

    // True anomaly
    MMFLOAT nu = 2.0 * atan2(sqrt(1.0 + e) * sin(E / 2.0), sqrt(1.0 - e) * cos(E / 2.0));
    MMFLOAT r = a * (1.0 - e * cos(E));

    // Argument of latitude
    MMFLOAT i_rad = i * M_PI / 180.0;
    MMFLOAT Omega_rad = Omega * M_PI / 180.0;
    MMFLOAT w_rad = w * M_PI / 180.0;
    MMFLOAT u = nu + (w_rad - Omega_rad);

    // Heliocentric rectangular coords
    MMFLOAT xh = r * (cos(Omega_rad) * cos(u) - sin(Omega_rad) * sin(u) * cos(i_rad));
    MMFLOAT yh = r * (sin(Omega_rad) * cos(u) + cos(Omega_rad) * sin(u) * cos(i_rad));
    MMFLOAT zh = r * (sin(u) * sin(i_rad));

    // Earth heliocentric coords (simplified Meeus)
    MMFLOAT L_e = 100.466457 + 36000.76982779 * T;
    MMFLOAT a_e = 1.000001018;
    MMFLOAT e_e = 0.01670862 - 0.000042037 * T;
    MMFLOAT i_e = 0.00005;
    MMFLOAT Omega_e = -11.26064 - 0.000013 * T;
    MMFLOAT w_e = 102.93735 + 0.000046 * T;

    MMFLOAT M_e = fmod(L_e - w_e, 360.0);
    if (M_e < 0.0)
      M_e += 360.0;
    MMFLOAT M_e_rad = M_e * M_PI / 180.0;
    MMFLOAT E_e = M_e_rad;
    for (int iter = 0; iter < 5; iter++)
      E_e -= (E_e - e_e * sin(E_e) - M_e_rad) / (1.0 - e_e * cos(E_e));
    MMFLOAT nu_e = 2.0 * atan2(sqrt(1.0 + e_e) * sin(E_e / 2.0), sqrt(1.0 - e_e) * cos(E_e / 2.0));
    MMFLOAT r_e = a_e * (1.0 - e_e * cos(E_e));
    MMFLOAT i_e_rad = i_e * M_PI / 180.0;
    MMFLOAT Omega_e_rad = Omega_e * M_PI / 180.0;
    MMFLOAT w_e_rad = w_e * M_PI / 180.0;
    MMFLOAT u_e = nu_e + (w_e_rad - Omega_e_rad);
    MMFLOAT x_e = r_e * (cos(Omega_e_rad) * cos(u_e) - sin(Omega_e_rad) * sin(u_e) * cos(i_e_rad));
    MMFLOAT y_e = r_e * (sin(Omega_e_rad) * cos(u_e) + cos(Omega_e_rad) * sin(u_e) * cos(i_e_rad));
    MMFLOAT z_e = r_e * (sin(u_e) * sin(i_e_rad));

    // Geocentric coords
    MMFLOAT xg = xh - x_e;
    MMFLOAT yg = yh - y_e;
    MMFLOAT zg = zh - z_e;

    // Ecliptic longitude/latitude
    MMFLOAT lambda = atan2(yg, xg);
    MMFLOAT beta = atan2(zg, sqrt(xg * xg + yg * yg));

    // Obliquity of the ecliptic
    MMFLOAT eps = (23.439291 - 0.0130042 * T) * M_PI / 180.0;

    // Equatorial coords
    MMFLOAT ra_rad = atan2(sin(lambda) * cos(eps) - tan(beta) * sin(eps), cos(lambda));
    MMFLOAT dec_rad = asin(sin(beta) * cos(eps) + cos(beta) * sin(eps) * sin(lambda));

    celestial.RA = fmod(ra_rad * 12.0 / M_PI + 24.0, 24.0);
    celestial.Dec = dec_rad * 180.0 / M_PI;

    // --- Topocentric correction for planets ---
    MMFLOAT dist_au = sqrt(xg * xg + yg * yg + zg * zg);

    // Convert to radians
    const MMFLOAT DEG2RAD = M_PI / 180.0;
    const MMFLOAT RAD2DEG = 180.0 / M_PI;

    MMFLOAT ra = celestial.RA * 15.0 * DEG2RAD;
    MMFLOAT dec = celestial.Dec * DEG2RAD;
    MMFLOAT phi = latitude * DEG2RAD;

    // Horizontal parallax (radians)
    MMFLOAT pi = asin(6378.137 / (dist_au * 149597870.7));

    // Hour angle
    MMFLOAT H = (sidereal * 15.0 * DEG2RAD) - ra;

    MMFLOAT dRA = -(pi * cos(phi) * sin(H)) / cos(dec);
    MMFLOAT dDec = -pi * (sin(phi) * cos(dec) - cos(phi) * cos(H) * sin(dec));

    MMFLOAT ra_corr = ra + dRA;
    MMFLOAT dec_corr = dec + dDec;

    MMFLOAT ra_hours = (ra_corr * RAD2DEG) / 15.0;
    ra_hours = fmod(ra_hours, 24.0);
    if (ra_hours < 0.0)
      ra_hours += 24.0;

    celestial.RA = ra_hours;
    celestial.Dec = dec_corr * RAD2DEG;

    return celestial;
  }
  // ---------------- MOON ----------------
  // Fundamental arguments (degrees)
  MMFLOAT L0 = 218.3164477 + 481267.88123421 * T - 0.0015786 * T * T; // Mean longitude
  MMFLOAT D = 297.8501921 + 445267.1114034 * T - 0.0018819 * T * T;   // Mean elongation
  MMFLOAT M = 357.5291092 + 35999.0502909 * T - 0.0001536 * T * T;    // Sun's mean anomaly
  MMFLOAT Mm = 134.9633964 + 477198.8675055 * T + 0.0087414 * T * T;  // Moon's mean anomaly
  MMFLOAT F = 93.2720950 + 483202.0175233 * T - 0.0036539 * T * T;    // Argument of latitude

  // Longitude of ascending node
  MMFLOAT Omega = 125.04452 - 1934.136261 * T;

  // Convert to radians
  MMFLOAT L0_rad = fmod(L0, 360.0) * M_PI / 180.0;
  MMFLOAT D_rad = fmod(D, 360.0) * M_PI / 180.0;
  MMFLOAT M_rad = fmod(M, 360.0) * M_PI / 180.0;
  MMFLOAT Mm_rad = fmod(Mm, 360.0) * M_PI / 180.0;
  MMFLOAT F_rad = fmod(F, 360.0) * M_PI / 180.0;
  MMFLOAT Om_rad = fmod(Omega, 360.0) * M_PI / 180.0;

  // Periodic terms for longitude (degrees)
  MMFLOAT Sigma_l = 6.288774 * sin(Mm_rad) + 1.274027 * sin(2 * D_rad - Mm_rad) + 0.658314 * sin(2 * D_rad) + 0.213618 * sin(2 * Mm_rad) - 0.185116 * sin(M_rad) - 0.114332 * sin(2 * F_rad);

  // Latitude terms (degrees)
  MMFLOAT Sigma_b = 5.128122 * sin(F_rad) + 0.280602 * sin(Mm_rad + F_rad) + 0.277693 * sin(Mm_rad - F_rad) + 0.173237 * sin(2 * D_rad - F_rad);

  // Distance terms (km)
  MMFLOAT Sigma_r = -20905.355 * cos(Mm_rad) - 3699.111 * cos(2 * D_rad - Mm_rad) - 2955.968 * cos(2 * D_rad) - 569.925 * cos(2 * Mm_rad);

  // Geocentric ecliptic coords
  MMFLOAT lambda = L0 + Sigma_l;
  MMFLOAT beta = Sigma_b;
  MMFLOAT Delta = 385000.56 + Sigma_r;

  // Nutation
  MMFLOAT delta_psi = (-17.20 * sin(Om_rad) - 1.32 * sin(2 * L0_rad)) / 3600.0;
  MMFLOAT delta_eps = (9.20 * cos(Om_rad) + 0.57 * cos(2 * L0_rad)) / 3600.0;
  lambda += delta_psi;

  // Obliquity
  MMFLOAT eps0 = 23.439291 - 0.0130042 * T;
  MMFLOAT epsilon = eps0 + delta_eps;

  // Convert to radians
  MMFLOAT lambda_rad = fmod(lambda, 360.0) * M_PI / 180.0;
  MMFLOAT beta_rad = beta * M_PI / 180.0;
  MMFLOAT epsilon_rad = epsilon * M_PI / 180.0;

  // Equatorial coords
  MMFLOAT ra_rad = atan2(sin(lambda_rad) * cos(epsilon_rad) - tan(beta_rad) * sin(epsilon_rad),
                         cos(lambda_rad));
  MMFLOAT dec_rad = asin(sin(beta_rad) * cos(epsilon_rad) + cos(beta_rad) * sin(epsilon_rad) * sin(lambda_rad));

  // Horizontal parallax
  MMFLOAT sin_pi = 6378.14 / Delta;

  // Observer latitude
  MMFLOAT lat_rad = latitude * M_PI / 180.0;
  MMFLOAT rho_sin_phi = sin(lat_rad);
  MMFLOAT rho_cos_phi = cos(lat_rad);

  // Hour angle
  MMFLOAT H = sidereal * 15.0 * M_PI / 180.0 - ra_rad;

  // Topocentric corrections
  MMFLOAT delta_ra = atan2(-rho_cos_phi * sin_pi * sin(H),
                           cos(dec_rad) - rho_cos_phi * sin_pi * cos(H));
  MMFLOAT ra_topo = ra_rad + delta_ra;
  MMFLOAT dec_topo = atan2((sin(dec_rad) - rho_sin_phi * sin_pi) * cos(delta_ra),
                           cos(dec_rad) - rho_cos_phi * sin_pi * cos(H));

  celestial.RA = fmod(ra_topo * 12.0 / M_PI + 24.0, 24.0);
  celestial.Dec = dec_topo * 180.0 / M_PI;

  return celestial;
}

/**
 * @brief Apply proper motion and precession corrections to J2000 coordinates
 *
 * Takes J2000 epoch coordinates and proper motion values, then applies:
 * 1. Proper motion correction for elapsed time since J2000
 * 2. Precession correction from J2000 to current date using Meeus Chapter 21
 *
 * @param ra0 Right Ascension at J2000 epoch in hours (0-24)
 * @param dec0 Declination at J2000 epoch in degrees (-90 to +90)
 * @param pm_ra Proper motion in RA in arcseconds per year
 * @param pm_dec Proper motion in Dec in arcseconds per year
 * @return struct s_RADec with corrected RA (hours) and Dec (degrees)
 */
struct s_RADec applyProperMotionAndPrecession(MMFLOAT ra0, MMFLOAT dec0, MMFLOAT pm_ra, MMFLOAT pm_dec, MMFLOAT T)
{
  struct s_RADec result;
  const MMFLOAT DEG2RAD = M_PI / 180.0;
  const MMFLOAT RAD2DEG = 180.0 / M_PI;

  // Years since J2000.0 for proper motion
  MMFLOAT years = T * 100.0;

  // Apply proper motion (convert arcsec/yr to degrees and hours)
  // pm_ra already includes cos(dec) factor from catalog
  MMFLOAT ra_corrected = ra0 + (pm_ra / 3600.0) * years / 15.0; // arcsec to hours
  MMFLOAT dec_corrected = dec0 + (pm_dec / 3600.0) * years;     // arcsec to degrees

  // Precession from J2000.0 to current date (Meeus Chapter 21)
  // Precession angles in arcseconds
  MMFLOAT zeta_A = (2306.2181 + 1.39656 * T - 0.000139 * T * T) * T +
                   (0.30188 - 0.000344 * T) * T * T + 0.017998 * T * T * T;
  MMFLOAT z_A = (2306.2181 + 1.39656 * T - 0.000139 * T * T) * T +
                (1.09468 + 0.000066 * T) * T * T + 0.018203 * T * T * T;
  MMFLOAT theta_A = (2004.3109 - 0.85330 * T - 0.000217 * T * T) * T -
                    (0.42665 + 0.000217 * T) * T * T - 0.041833 * T * T * T;

  // Convert to radians
  MMFLOAT zeta = zeta_A / 3600.0 * DEG2RAD;
  MMFLOAT z = z_A / 3600.0 * DEG2RAD;
  MMFLOAT theta = theta_A / 3600.0 * DEG2RAD;

  // Convert input coordinates to radians
  MMFLOAT ra0_rad = ra_corrected * 15.0 * DEG2RAD; // hours to radians
  MMFLOAT dec0_rad = dec_corrected * DEG2RAD;

  // Apply precession rotation (Meeus equations 21.4)
  MMFLOAT A_prec = cos(dec0_rad) * sin(ra0_rad + zeta);
  MMFLOAT B_prec = cos(theta) * cos(dec0_rad) * cos(ra0_rad + zeta) - sin(theta) * sin(dec0_rad);
  MMFLOAT C_prec = sin(theta) * cos(dec0_rad) * cos(ra0_rad + zeta) + cos(theta) * sin(dec0_rad);

  // Calculate precessed coordinates
  MMFLOAT ra_rad = atan2(A_prec, B_prec) + z;
  MMFLOAT dec_rad = asin(C_prec);

  // Convert back to hours and degrees
  result.RA = ra_rad * RAD2DEG / 15.0;
  result.Dec = dec_rad * RAD2DEG;

  // Normalize RA to 0-24 range
  while (result.RA < 0.0)
    result.RA += 24.0;
  while (result.RA >= 24.0)
    result.RA -= 24.0;

  return result;
}

/**
 * @brief Calculate Julian centuries from J2000.0 epoch
 *
 * Converts date/time to Julian centuries (T) measured from the
 * J2000.0 epoch (2000 Jan 1.5 TT = JD 2451545.0).
 *
 * @param day Day of month (1-31)
 * @param month Month (1-12)
 * @param year Full year (e.g., 2025)
 * @param hour Hour (0-23) UTC
 * @param minute Minute (0-59)
 * @param second Second (0-59)
 * @return Julian centuries from J2000.0
 */
MMFLOAT getJulianCenturies(int day, int month, int year, int hour, int minute, int second)
{
  int a = (14 - month) / 12;
  int y = year + 4800 - a;
  int m = month + 12 * a - 3;
  int jdn = day + (153 * m + 2) / 5 + 365 * y + y / 4 - y / 100 + y / 400 - 32045;
  MMFLOAT jd = (MMFLOAT)jdn + (hour - 12.0) / 24.0 + minute / 1440.0 + second / 86400.0;

  return (jd - 2451545.0) / 36525.0;
}

// Returns the index of name in starCatalog (case-insensitive) or -1 if not found.
// Uses binary search on the first letter for efficiency.
static int findStarInCatalog(const char *name)
{
  if (!name[0]) return -1;
  int numStars = sizeof(starCatalog) / sizeof(starCatalog[0]);
  char firstChar = toupper((unsigned char)name[0]);
  int low = 0, high = numStars - 1, foundIndex = -1;
  while (low <= high)
  {
    int mid = (low + high) / 2;
    char c = toupper((unsigned char)starCatalog[mid].name[0]);
    if (c == firstChar)      { foundIndex = mid; break; }
    else if (c < firstChar)  low = mid + 1;
    else                     high = mid - 1;
  }
  if (foundIndex < 0) return -1;
  int startIndex = foundIndex;
  while (startIndex > 0 && toupper((unsigned char)starCatalog[startIndex - 1].name[0]) == firstChar)
    startIndex--;
  int endIndex = foundIndex;
  while (endIndex < numStars - 1 && toupper((unsigned char)starCatalog[endIndex + 1].name[0]) == firstChar)
    endIndex++;
  for (int i = startIndex; i <= endIndex; i++)
    if (strcasecmp(name, starCatalog[i].name) == 0)
      return i;
  return -1;
}

// Writes star.RA and star.Dec into the optional bodyRA/bodyDec output variables
// when the caller parsed 4 output arguments (argc == 7).
/** The floating point variable named, for a result. */
static MMFLOAT *float_variable(const char *name) {
    MMFLOAT *result = (MMFLOAT *) findvar(name, V_FIND);
    if (!(vartbl[VarIndex].type & T_NBR)) error_throw_ex(kError, "Not a float variable");
    if (vartbl[VarIndex].type & T_CONST) error_throw_ex(kError, "Cannot change a constant");
    return result;
}

static void assignOptionalRaDec(struct s_RADec star, int argc, char **argv)
{
  if (argc != 7) return;
  MMFLOAT *bodyRA = float_variable(argv[4]);
  MMFLOAT *bodyDec = float_variable(argv[6]);
  *bodyRA = star.RA;
  *bodyDec = star.Dec;
}

// a function's token, which carries its opening bracket (a tokenised line's MID$( is one byte)
#define ISFUNTOKEN(c) ((unsigned char)(c) >= C_BASETOKEN && (tokentype((unsigned char)(c)) & T_FUN))

// Returns a pointer past the end of the first string-expression token at p.
// Handles: string literals "...", simple variables (name / name$), and single function calls like MID$(s$,1,3) or
// UPPER$(s$). (The CMM2's: a function is its token, which carries its bracket.)
static const char *findStringExprEnd(const char *p)
{
  if (*p == '"')
  {
    p++;
    while (*p && *p != '"')
      p++;
    if (*p == '"')
      p++;
    return p;
  }
  int depth = 0;
  if (ISFUNTOKEN(*p))
  {
    p++;
    depth = 1;
  }
  else
  {
    while (isnamechar(*p))
      p++;
    if (*p == '$' || *p == '%' || *p == '!')
      p++;
    if (*p == '(')
    {
      p++;
      depth = 1;
    }
  }
  while (*p && depth > 0)
  {
    if      (*p == '(' || ISFUNTOKEN(*p)) depth++;
    else if (*p == ')') { if (--depth == 0) { p++; break; } }
    else if (*p == '"') { p++; while (*p && *p != '"') p++; }
    p++;
  }
  return p;
}

// Returns 1 if the first token in cmd is a string expression (literal, explicit $
// variable/function, or a DIM s AS STRING variable).  On success nameBuf receives
// the null-terminated C string and *rest points to the start of the remaining
// arguments so the caller can pass it straight to getcsargs().
// Returns 0 without side-effects when the first token is not a string expression.
//
// Because evaluate() sees exactly the expression token (a copy of it), both space and comma work as separators
// between the name and the output variables, matching the plain-text keyword syntax.
static int tryGetStringArg(const char *cmd, char *nameBuf, int nameBufLen, const char **rest)
{
  const char *p = cmd;
  while (*p == ' ')
    p++;
  if (!*p)
    return 0;

  int isStrExpr = (*p == '"'); // string literal

  if (!isStrExpr)
  {
    // Declared string variable without '$' suffix (DIM s AS STRING).
    // V_NOFIND_NULL is safe on plain keywords — returns NULL without auto-creating.
    // (Only on a name: findvar raises "Variable name" on anything else, such as a function's token: the CMM2's.)
    // (Nor on a FUNCTION's call: findvar would evaluate its arguments as indices, the PicoMite's #102.)
    if (isnamestart(*p) && FindSubFun(p, 1) < 0 && findvar_type(p, V_NOFIND_NULL) != NULL && (vartbl[VarIndex].type & T_STR))
      isStrExpr = 1;
  }

  if (!isStrExpr)
  {
    // '$' before the first top-level comma: explicit string variable (s$) or
    // string function (MID$(...), UPPER$(...), etc.)
    const char *q = p;
    int depth = 0;
    while (*q)
    {
      if      (depth == 0 && ISFUNTOKEN(*q) && (tokentype((unsigned char)*q) & T_STR)) { isStrExpr = 1; break; }
      else if (*q == '(' || ISFUNTOKEN(*q)) depth++;
      else if (*q == ')')                  depth--;
      else if (*q == '$' && depth == 0)  { isStrExpr = 1; break; }
      else if (*q == ',' && depth == 0)    break;
      q++;
    }
  }

  if (!isStrExpr)
    return 0;

  // Find exactly where the expression token ends, then null-terminate there.
  // evaluate() throws "Expression syntax" if a non-delimiter follows the result;
  // by terminating at the token boundary we ensure it sees '\0' as the terminator,
  // which lets space or comma work as the separator to the next argument.
  const char *exprEnd = findStringExprEnd(p);

  // Skip past any spaces after the expression to check for infix operators or
  // the separator before the next argument.  We do this once and reuse 'after'
  // for both the operator-rejection check and the final rest-pointer value.
  const char *after = exprEnd;
  while (*after == ' ')
    after++;
  if (*after == '+' || *after == '-' || *after == '*' || *after == '/' || *after == '&')
    return 0;
  if (!*after)
    return 0; // nothing follows; at least alt and az are required

  // the expression alone, for evaluate(): a copy (the PicoMite's ended it in place, in the program)
  char *expr = GetTempMemory(STRINGSIZE);
  int exprLen = exprEnd - p < STRINGSIZE - 1 ? exprEnd - p : STRINGSIZE - 1;
  memcpy(expr, p, exprLen);
  expr[exprLen] = '\0';

  MMFLOAT f = 0;
  MMINTEGER i64 = 0;
  char *s = NULL;
  int type = T_NOTYPE;
  evaluate(expr, &f, &i64, &s, &type, false);

  if (!(type & T_STR) || s == NULL)
    return 0;

  // Skip optional comma separator, consistent with plain-text keyword syntax:
  //   STAR MOON alt, az  (space sep)  vs  STAR s$, alt, az  (comma sep)
  if (*after == ',')
  {
    after++;
    while (*after == ' ')
      after++;
  }
  if (!*after)
    return 0;

  int len = (int)(unsigned char)*s; // MMBasic string: first byte is length
  if (len >= nameBufLen)
    len = nameBufLen - 1;
  memcpy(nameBuf, s + 1, len);
  nameBuf[len] = '\0';

  *rest = after; // points to "alt, az ..."
  return 1;
}

static void cmd_exec_star(int day, int month, int year, int hour, int minute, int second, MMFLOAT longitude, MMFLOAT latitude, const char *cmd)
{
  const char *tp;
  MMFLOAT *altitude, *azimuth;
  struct s_RADec star;

  // Get Julian centuries from J2000.0
  MMFLOAT T = getJulianCenturies(day, month, year, hour, minute, second);

  // Calculate Local Sidereal Time
  MMFLOAT sidereal = getSiderealTime(day, month, year, hour, minute, second, longitude);

  // Handle string literal / string variable as the body name:
  //   STAR "Aldebaran", alt, az   or   STAR s$, alt, az   or   STAR s, alt, az  (DIM s AS STRING)
  {
    char nameBuf[32];
    const char *rest;
    if (tryGetStringArg(cmd, nameBuf, sizeof(nameBuf), &rest))
    {
      // rest points past the comma; getcsargs gives the same argc layout as the
      // plain-keyword paths: argc==3 (alt,az) or argc==7 (alt,az,bodyRA,bodyDec)
      getargs(&rest, 7, DELIM_COMMA);
      if (!(argc == 3 || argc == 7))
        ERROR_ARGUMENT_COUNT;
      altitude = float_variable(argv[0]);
      azimuth = float_variable(argv[2]);

      int planetBody = -1;
      if      (strcasecmp(nameBuf, "MOON")    == 0) planetBody = BODY_MOON;
      else if (strcasecmp(nameBuf, "SUN")     == 0) planetBody = BODY_SUN;
      else if (strcasecmp(nameBuf, "MERCURY") == 0) planetBody = BODY_MERCURY;
      else if (strcasecmp(nameBuf, "VENUS")   == 0) planetBody = BODY_VENUS;
      else if (strcasecmp(nameBuf, "MARS")    == 0) planetBody = BODY_MARS;
      else if (strcasecmp(nameBuf, "JUPITER") == 0) planetBody = BODY_JUPITER;
      else if (strcasecmp(nameBuf, "SATURN")  == 0) planetBody = BODY_SATURN;
      else if (strcasecmp(nameBuf, "URANUS")  == 0) planetBody = BODY_URANUS;
      else if (strcasecmp(nameBuf, "NEPTUNE") == 0) planetBody = BODY_NEPTUNE;

      if (planetBody >= 0)
      {
        star = getCelestialPosition(planetBody, T, latitude, sidereal);
        localRA(star, altitude, azimuth, latitude, sidereal);
        assignOptionalRaDec(star, argc, argv);
        return;
      }

      int starIndex = findStarInCatalog(nameBuf);
      if (starIndex < 0)
        error_throw_ex(kError, "Unknown body");

      MMFLOAT ra0 = starCatalog[starIndex].ra_deg / 15.0;
      MMFLOAT dec0 = starCatalog[starIndex].dec_deg;
      MMFLOAT pm_ra = starCatalog[starIndex].pm_ra;
      MMFLOAT pm_dec = starCatalog[starIndex].pm_dec;
      star = applyProperMotionAndPrecession(ra0, dec0, pm_ra, pm_dec, T);
      localRA(star, altitude, azimuth, latitude, sidereal);
      assignOptionalRaDec(star, argc, argv);
      return;
    }
  }

  if ((tp = checkstring(cmd, "MOON")) ||
      (tp = checkstring(cmd, "SUN")) ||
      (tp = checkstring(cmd, "MERCURY")) ||
      (tp = checkstring(cmd, "VENUS")) ||
      (tp = checkstring(cmd, "MARS")) ||
      (tp = checkstring(cmd, "JUPITER")) ||
      (tp = checkstring(cmd, "SATURN")) ||
      (tp = checkstring(cmd, "URANUS")) ||
      (tp = checkstring(cmd, "NEPTUNE")))
  {
    getargs(&tp, 7, DELIM_COMMA);
    if (!(argc == 3 || argc == 7))
      ERROR_ARGUMENT_COUNT;
    altitude = float_variable(argv[0]);
    azimuth = float_variable(argv[2]);
    if (checkstring(cmd, "MOON"))
      star = getCelestialPosition(BODY_MOON, T, latitude, sidereal);
    else if (checkstring(cmd, "SUN"))
      star = getCelestialPosition(BODY_SUN, T, latitude, sidereal);
    else if (checkstring(cmd, "MERCURY"))
      star = getCelestialPosition(BODY_MERCURY, T, latitude, sidereal);
    else if (checkstring(cmd, "VENUS"))
      star = getCelestialPosition(BODY_VENUS, T, latitude, sidereal);
    else if (checkstring(cmd, "MARS"))
      star = getCelestialPosition(BODY_MARS, T, latitude, sidereal);
    else if (checkstring(cmd, "JUPITER"))
      star = getCelestialPosition(BODY_JUPITER, T, latitude, sidereal);
    else if (checkstring(cmd, "SATURN"))
      star = getCelestialPosition(BODY_SATURN, T, latitude, sidereal);
    else if (checkstring(cmd, "URANUS"))
      star = getCelestialPosition(BODY_URANUS, T, latitude, sidereal);
    else  // NEPTUNE, one of them has matched
      star = getCelestialPosition(BODY_NEPTUNE, T, latitude, sidereal);
    localRA(star, altitude, azimuth, latitude, sidereal);
    if (argc == 7)
    {
      MMFLOAT *bodyRA = float_variable(argv[4]);
      MMFLOAT *bodyDec = float_variable(argv[6]);
      *bodyRA = star.RA;
      *bodyDec = star.Dec;
    }
    return;
  }

  // Check if cmdline matches a star name in the catalog using binary search + checkstring
  {
    int numStars = sizeof(starCatalog) / sizeof(starCatalog[0]);
    int starIndex = -1;

    // Get first character of star name from command (skip leading spaces)
    const char *p = cmd;
    while (*p == ' ')
      p++;
    if (*p == '\0')
      goto manual_entry; // No star name provided, fall through to manual entry

    char firstChar = toupper(*p);

    // Binary search to find any star starting with this letter
    int low = 0;
    int high = numStars - 1;
    int foundIndex = -1;

    while (low <= high)
    {
      int mid = (low + high) / 2;
      char catalogFirstChar = toupper(starCatalog[mid].name[0]);

      if (catalogFirstChar == firstChar)
      {
        foundIndex = mid;
        break;
      }
      else if (catalogFirstChar < firstChar)
        low = mid + 1;
      else
        high = mid - 1;
    }

    if (foundIndex < 0)
      goto manual_entry; // No star starting with this letter

    // Expand backwards to find the first star with this initial letter
    int startIndex = foundIndex;
    while (startIndex > 0 && toupper(starCatalog[startIndex - 1].name[0]) == firstChar)
      startIndex--;

    // Expand forwards to find the last star with this initial letter
    int endIndex = foundIndex;
    while (endIndex < numStars - 1 && toupper(starCatalog[endIndex + 1].name[0]) == firstChar)
      endIndex++;

    // Now check each star in this range using checkstring
    for (int i = startIndex; i <= endIndex; i++)
    {
      tp = checkstring(cmd, (char *)starCatalog[i].name);
      if (tp != NULL)
      {
        starIndex = i;
        break;
      }
    }

    if (starIndex >= 0)
    {
      // Found a star - tp now points after the matched star name
      getargs(&tp, 7, DELIM_COMMA);
      if (!(argc == 3 || argc == 7))
        ERROR_ARGUMENT_COUNT;
      altitude = float_variable(argv[0]);
      azimuth = float_variable(argv[2]);

      // Get star data and apply corrections
      MMFLOAT ra0 = starCatalog[starIndex].ra_deg / 15.0; // Convert degrees to hours
      MMFLOAT dec0 = starCatalog[starIndex].dec_deg;
      MMFLOAT pm_ra = starCatalog[starIndex].pm_ra;
      MMFLOAT pm_dec = starCatalog[starIndex].pm_dec;
      star = applyProperMotionAndPrecession(ra0, dec0, pm_ra, pm_dec, T);
      localRA(star, altitude, azimuth, latitude, sidereal);
      if (argc == 7)
      {
        MMFLOAT *bodyRA = float_variable(argv[4]);
        MMFLOAT *bodyDec = float_variable(argv[6]);
        *bodyRA = star.RA;
        *bodyDec = star.Dec;
      }
      return;
    }
  }

manual_entry:
  // Guard against an unrecognised body name (e.g. "STAR fred a,b,c,d"): none of the
  // planet or catalog-star matches above fired. The name forms put the body name first,
  // separated by whitespace from the alt variable, so the first field carries two tokens
  // ("fred a"). A genuine manual RA/Dec entry always starts with a single lvalue that is
  // immediately followed by a comma. If we see "<name> <token>" we must report the bad
  // name rather than silently misparsing it as a manual entry (which leaves outputs as-is).
  {
    const char *np = cmd;
    while (*np == ' ') np++;
    if (isalpha((unsigned char)*np))
    {
      const char *nq = np;
      while (isalnum((unsigned char)*nq) || *nq == '_' || *nq == '.') nq++;
      const char *nr = nq;
      while (*nr == ' ') nr++;
      if (nr > nq && (isalnum((unsigned char)*nr) || *nr == '_' || *nr == '.' || *nr == '"'))
        error_throw_ex(kError, "Unknown body");
    }
  }
  // Fall through to manual RA/Dec entry
  {
    getargs(&cmd, 15, DELIM_COMMA);
    if (!(argc == 7 || argc == 11 || argc == 15))
      ERROR_ARGUMENT_COUNT;
    // get the two variables
    altitude = float_variable(argv[0]);
    azimuth = float_variable(argv[2]);

    // Get J2000.0 catalog coordinates
    MMFLOAT ra0 = getnumber(argv[4]);  // RA in hours (J2000)
    MMFLOAT dec0 = getnumber(argv[6]); // Dec in degrees (J2000)
    MMFLOAT pm_ra = 0.0;
    MMFLOAT pm_dec = 0.0;
    if (argc >= 11) /* (with RA and Dec out too: the PicoMite's ignored the proper motion then) */
    {
      pm_ra = getnumber(argv[8]);   // Proper motion in RA (arcsec/yr)
      pm_dec = getnumber(argv[10]); // Proper motion in Dec (arcsec/yr)
    }
    star = applyProperMotionAndPrecession(ra0, dec0, pm_ra, pm_dec, T);
    localRA(star, altitude, azimuth, latitude, sidereal);
    if (argc == 15)
    {
      MMFLOAT *bodyRA = float_variable(argv[12]);
      MMFLOAT *bodyDec = float_variable(argv[14]);
      *bodyRA = star.RA;
      *bodyDec = star.Dec;
    }
    return;
  }
}

// SLEW dRA1, dDec1, flipRA, flipDec, dRA2, dDec2, mountRA, mountDec, RAs, DECs, LST
// Computes slew deltas from current mount position to target, handling meridian flip if needed.
// dRA1/dDec1   - first move (hours/degrees), always populated; positive dRA = slew east
// flipRA       - RA flip motor move: +12h (east->west) or -12h (west->east), 0 = no flip.
//                Positive swings OTA over the top in the tracking direction (safe, CW down).
// flipDec      - Dec flip motor move: +180deg (east->west) or -180deg (west->east), 0 = no flip.
//                Direction sweeps OTA through the pole, keeping tube above horizontal.
// dRA2/dDec2   - second move (hours/degrees); zero if no flip needed. dDec2 always 0.
// mountRA      - sky RA the mount is currently pointing at (hours, 0-24)
// mountDec     - sky Dec the mount is currently pointing at (degrees, -90 to +90)
// RAs/DECs     - target sky position from STAR/ASTRO (hours/degrees)
// LST          - local sidereal time from LOCATE (hours, 0-24)
void cmd_slew(void)
{
  getargs(&cmdline, 21, DELIM_COMMA);
  if (argc != 21)
    ERROR_SYNTAX;

  MMFLOAT *dRA1 = float_variable(argv[0]);
  MMFLOAT *dDec1 = float_variable(argv[2]);
  MMFLOAT *flipRA = float_variable(argv[4]);
  MMFLOAT *flipDec = float_variable(argv[6]);
  MMFLOAT *dRA2 = float_variable(argv[8]);
  MMFLOAT *dDec2 = float_variable(argv[10]);

  MMFLOAT mountRA  = getnumber(argv[12]);
  MMFLOAT mountDec = getnumber(argv[14]);
  MMFLOAT RAs      = getnumber(argv[16]);
  MMFLOAT DECs     = getnumber(argv[18]);
  MMFLOAT LST      = getnumber(argv[20]);

  if (mountRA < 0.0 || mountRA >= 24.0 || RAs < 0.0 || RAs >= 24.0)
    error_throw_ex(kError, "RA must be 0-24 hours");
  if (mountDec < -90.0 || mountDec > 90.0 || DECs < -90.0 || DECs > 90.0)
    error_throw_ex(kError, "Declination must be -90 to +90 degrees");
  if (LST < 0.0 || LST >= 24.0)
    error_throw_ex(kError, "LST must be 0-24 hours");

  // Hour angles normalised to -12..+12; negative = east of meridian, positive = west
  MMFLOAT ha_c = LST - mountRA;
  while (ha_c >  12.0) ha_c -= 24.0;
  while (ha_c < -12.0) ha_c += 24.0;

  MMFLOAT ha_t = LST - RAs;
  while (ha_t >  12.0) ha_t -= 24.0;
  while (ha_t < -12.0) ha_t += 24.0;

  if ((ha_c < 0.0) == (ha_t < 0.0)) {
    // Same side of meridian: single slew, no flip
    MMFLOAT dra = RAs - mountRA;
    while (dra >  12.0) dra -= 24.0;
    while (dra < -12.0) dra += 24.0;
    *dRA1    = dra;
    *dDec1   = DECs - mountDec;
    *flipRA  = 0.0;
    *flipDec = 0.0;
    *dRA2    = 0.0;
    *dDec2   = 0.0;
  } else {
    // Opposite sides of meridian: flip required at HA = 0 (RA = LST)
    // Move 1: slew to the meridian, pre-positioning Dec to the target value
    MMFLOAT dra1 = LST - mountRA;
    while (dra1 >  12.0) dra1 -= 24.0;
    while (dra1 < -12.0) dra1 += 24.0;
    *dRA1  = dra1;
    *dDec1 = DECs - mountDec;

    // Flip directions chosen to swing OTA over the top (through polar direction).
    // East->west: RA advances in tracking direction (+12h), Dec sweeps toward pole (+180deg).
    // West->east: both reverse (-12h, -180deg).
    if (ha_c < 0.0) {
      *flipRA  =  12.0;
      *flipDec = 180.0;
    } else {
      *flipRA  = -12.0;
      *flipDec = -180.0;
    }

    // Move 2: from meridian to target (Dec already correct; dDec2 always 0)
    MMFLOAT dra2 = RAs - LST;
    while (dra2 >  12.0) dra2 -= 24.0;
    while (dra2 < -12.0) dra2 += 24.0;
    *dRA2  = dra2;
    *dDec2 = 0.0;
  }
}

/** ASTRO body alt, az [, ra, dec]: at LOCATION's place and time, as in version 8. */
void cmd_astro(void)
{
  if (!locatevalid)
    error_throw_ex(kError, "Location data not valid");
  cmd_exec_star(locateday, locatemonth, locateyear, locatehour, locateminute, locatesecond,
                locatelongitude, locatelatitude, cmdline);
}

/** STAR: as ASTRO, where and when the GPS receiver had its last fix. */
void cmd_star(void)
{
  const GpsData *gps = gps_data();
  if (!gps || !gps->valid)
    error_throw_ex(kError, "GPS data not valid");
  cmd_exec_star(gps->ut[0], gps->ut[1], gps->ut[2], gps->ut[3], gps->ut[4], gps->ut[5],
                gps->longitude, gps->latitude, cmdline);
}

/** LOCATION datetime$, latitude, longitude [, sidereal]: where and when ASTRO computes for. */
void cmd_location(void)
{
  MMFLOAT *sidereal = NULL;
  getargs(&cmdline, 7, DELIM_COMMA);
  if (!(argc == 5 || argc == 7))
    ERROR_SYNTAX;
  char *arg = getCstring(argv[0]);
  MMFLOAT lat = getnumber(argv[2]);
  if (lat < -90.0 || lat > 90.0)
    error_throw_ex(kError, "Invalid latitude");
  MMFLOAT lon = getnumber(argv[4]);
  if (lon < -180.0 || lon > 180.0)
    error_throw_ex(kError, "Invalid longitude");
  if (argc == 7)
  {
    sidereal = float_variable(argv[6]);
  }
  {
    int d, m, y, h, min, s, used = 0;
    if (sscanf(arg, " %d%*1[-/ :]%d%*1[-/ :]%d%*1[-/ :]%d%*1[-/ :]%d%*1[-/ :]%d %n",
            &d, &m, &y, &h, &min, &s, &used) != 6 || arg[used]) ERROR_SYNTAX;
    if (d > 1000)
    {
      int tmp = d;
      d = y;
      y = tmp;
    }
    if (y >= 0 && y < 100)
      y += 2000;
    if (d < 1 || d > 31 || m < 1 || m > 12 || y < 1902 || y > 2999)
      error_throw_ex(kError, "Invalid date");
    if (h < 0 || h > 23 || min < 0 || min > 59 || s < 0 || s > 59)
      error_throw_ex(kError, "Invalid time");
    locateday = d;
    locatemonth = m;
    locateyear = y;
    locatehour = h;
    locateminute = min;
    locatesecond = s;
    locatelatitude = lat;
    locatelongitude = lon;
    locatevalid = 1;
    // If a 4th argument is provided, calculate and set the sidereal time
    if (sidereal)
      *sidereal = getSiderealTime(d, m, y, h, min, s, lon);
  }
}
