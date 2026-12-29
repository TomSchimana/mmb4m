/*-*****************************************************************************

MMBasic for Linux (MMB4L)

options.h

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

#if !defined(MMB4L_OPTIONS_H)
#define MMB4L_OPTIONS_H

#include <stdbool.h>

#include "../Configuration.h"
#include "file.h"
#include "logger.h"
#include "mmresult.h"

#include <SDL_atomic.h>

/** Number of programmable function keys. */
#define OPTIONS_NUM_FN_KEYS     12

/** Maximum length of string that can be assigned to a programmable function key. */
#define OPTIONS_MAX_FN_KEY_LEN  64

/** Helper macro to conveniently set the global simulate option and update the features. */
#define OPTIONS_SET_SIMULATE(s) \
    mmb_options.simulate = s; \
    (void) features_init(&mmb_features, s);

typedef enum {
    kOptionAngle = 0,
    kOptionAudio,
    kOptionAutorun,
    kOptionAutoScale,
    kOptionBase,
    kOptionBreakKey,
    kOptionListCase, // Alphabetically ordered as if it were kOptionCase.
    kOptionCodePage,
    kOptionCompile,
    kOptionConsole,
    kOptionContinuationLines,
    kOptionDefaultColours, // Ahead of kOptionDefaultType, so "Default" does not take its name.
    kOptionDefaultMode,    // Likewise.
    kOptionDefaultType,
    kOptionEditFont,
    kOptionEditor,
    kOptionExplicitType,
    kOptionF1,
    kOptionF2,
    kOptionF3,
    kOptionF4,
    kOptionF5,
    kOptionF6,
    kOptionF7,
    kOptionF8,
    kOptionF9,
    kOptionF10,
    kOptionF11,
    kOptionF12,
    kOptionKeyboard,
    kOptionLog,
    kOptionPlatform,
    kOptionPrintScreenFormat,
    kOptionScreenKeyboard,
    kOptionSearchPath,
    kOptionSimulate,
    kOptionSyntaxHighlight,
    kOptionTab,
    kOptionTcpServerPort,
    kOptionTimezone,
    kOptionUdpServerPort,
#if defined(OPTION_TESTS)
    kOptionZBoolean,
    kOptionZFloat,
    kOptionZInteger,
    kOptionZString
#endif
} OptionsId;

typedef enum {
    kOptionTypeFloat   = 0x01, // Same as T_NBR
    kOptionTypeString  = 0x02, // Same as T_STR
    kOptionTypeInteger = 0x04, // Same as T_INT
    kOptionTypeBoolean = 0x40
} OptionsType;

typedef struct {
    const char *name;
    int ordinal;
} NameOrdinalPair;

/** The devices OPTION SIMULATE and -s know, NULL-terminated. */
extern const NameOrdinalPair options_simulate_map[];

typedef struct {
    const char *name;
    OptionsId id;
    OptionsType type;
    bool saved;
    const char *default_value;
    const NameOrdinalPair *enum_map;
} OptionsDefinition;

typedef struct {
    const char *name;
    const char *command; // Command to run for the given editor.
    bool blocking;       // Does the editor command block.
} OptionsEditor;

typedef enum { kRadians, kDegrees } OptionsAngle;

typedef enum {
    kConsoleNone = 0x0,
    kSerial = 0x1,
    kScreen = 0x2,
    kBoth = 0x3
} OptionsConsole;

typedef enum {
    kSimulateUnspecified = 0,
    kSimulateMmb4l,
    kSimulateMmb4w,
    kSimulateCmm2,
    kSimulateGamemite,
    kSimulatePicocalc,
    kSimulatePicomiteHdmi,
    kSimulatePicomiteVga,
    kSimulatePicomiteVgaUsb,
    kSimulateMmb4m,  // MMB4L under its name on a Mac
    kSimulateCount,
} OptionsSimulate;

/** The device without a board's -s: MMB4M on a Mac, MMB4L elsewhere. They differ in name only. */
#if defined(__APPLE__)
#define SIMULATE_HOST       kSimulateMmb4m
#define SIMULATE_HOST_NAME  "MMB4M"
#else
#define SIMULATE_HOST       kSimulateMmb4l
#define SIMULATE_HOST_NAME  "MMB4L"
#endif

static inline bool simulate_is_host(OptionsSimulate simulate) {
    return simulate == kSimulateMmb4l || simulate == kSimulateMmb4m;
}

typedef enum { kTitle, kLower, kUpper } OptionsListCase;

/** Milliseconds a program has to answer a request, unless OPTION TCP SERVER PORT says otherwise. */
#define OPTIONS_TCP_TIMEOUT  5000

/** OPTION TIMEZONE OFF; otherwise -48 to 56 quarter hours. */
#define OPTIONS_TIMEZONE_OFF  127

/** OPTION PRINTSCREEN FORMAT: the file Print Screen saves. */
typedef enum {
    kPrintScreenDefault,
    kPrintScreenBmp,
    kPrintScreenPng,
} OptionsPrintScreen;

/** OPTION COMPILE, as on the PicoMite and the CMM2; see core/compile.h. */
typedef enum { kCompileOff, kCompileOn, kCompileShadow } OptionsCompile;

/** The PicoMite's 16 colours by name, as OPTION DEFAULT COLOURS takes them, NULL-terminated. */
extern const NameOrdinalPair options_colour_map[];

/**
 * The options of the PicoMite and the CMM2 that set up their hardware (pins,
 * displays, clocks, radios, drives, the console's port), ending in NULL:
 * OPTION and MM.INFO(OPTION ...) refuse them with "Not supported on this
 * platform".
 */
extern const char *const options_hardware[];

/** The boards OPTION RESET name sets the PicoMite up for, ending in NULL. */
extern const char *const options_boards[];

/** Colour n (0 to 15) of options_colour_map as the drawing takes it. */
uint32_t options_colour_rgb(int n);

typedef struct {
    OptionsAngle angle;
    int autorun;              // OPTION AUTORUN ON: AUTORUN.BAS runs when MMBasic starts without a program
    bool autorun_noreset;     // Its NORESET, kept and listed; MMB4M has no restart after a fault
    bool audio;
    bool auto_scale;
    int base;
    SDL_atomic_t break_key;  // Accessed by main + keybuf threads
    const char *codepage;    // Pointer to one of the arrays/maps declared in 'codepage.h'
    OptionsPrintScreen printscreen_format;  // OPTION PRINTSCREEN FORMAT, saved
    OptionsCompile compile;  // OPTION COMPILE, saved; from the next RUN on
    OptionsConsole console;
    char default_type;
    int edit_font;            // OPTION EDIT FONT: the font of the editor in the window, 1 for the prompt's
    char editor[STRINGSIZE];  // TODO: should probably be shorter
    char explicit_type;
    char fn_keys[OPTIONS_NUM_FN_KEYS][OPTIONS_MAX_FN_KEY_LEN + 1];
    OptionsListCase list_case;
    LoggerLevel log;
    int screen_keyboard;       // OPTION SCREEN KEYBOARD: percent of the screen, 0 for none
    bool screen_keyboard_hold;  // Its M: a finger holds Shift and the like, else a tap does
    char search_path[STRINGSIZE];
    OptionsSimulate simulate;
    bool syntax_highlight;
    char tab;
    int timezone;             // OPTION TIMEZONE in quarter hours from UTC, or OPTIONS_TIMEZONE_OFF
    int tcp_port, udp_port;    // OPTION TCP SERVER PORT, UDP SERVER PORT; 0: none
    int tcp_timeout;           // ms the program has to answer a request
    char timezone_rule[32];   // its daylight saving rule: EU, US, AU, NZ, a quoted one, or ""
    bool continuation_lines;  // OPTION CONTINUATION LINES, as on the PicoMite
    bool default_colours;     // OPTION DEFAULT COLOURS set: default_fc and default_bc replace the device's
    uint32_t default_fc;      // One of the PicoMite's 16 colours (options_colour_map), as the drawing takes it
    uint32_t default_bc;
    int default_mode;         // OPTION DEFAULT MODE: the mode a program starts in, 0 for mode 1
    char platform[32];        // OPTION PLATFORM's name, as the PicoMite keeps it (31 characters), "" unset
    OptionsSimulate platform_device;  // The -s device it was set for, and holds for
    char keyboard[5];         // OPTION KEYBOARD's layout as the boards name it, "None" after DISABLE, "" unset
    int default_depth;        // Its colour depth, 8 or 16 (the CMM2 V8's; MMB4M draws in 32 bits)
    OptionsSimulate default_mode_device;  // The -s device it was set for, and holds for

#if defined OPTION_TESTS
    bool    zboolean;
    MMFLOAT zfloat;
    int     zinteger;
    char    zstring[32];
#endif
} Options;

typedef void (*OPTIONS_WARNING_CB) (const char *);

extern Options mmb_options;
extern OptionsDefinition options_definitions[];
extern OptionsEditor options_editors[];
extern char options_filename[PATH_MAX];

/**@brief Initialises the options. */
void options_init(Options *options);

/** @brief Decodes a C-string that has been encoded using options_encode_string(). */
MmResult options_decode_string(const char *encoded, char *decoded);

/**
 * @brief Encodes a C-string so that any unprintable characters are escaped.
 *
 * 0x0a => \n
 * 0x0d => \r
 * "    => \"
 * \    => \\
 * Other ASCII codes < 0x20 or > 0x7E         => \###
 * where ### is the 3-digit octal ASCII code
 */
MmResult options_encode_string(const char *unencoded, char *encoded);

/** @brief Gets the OptionsDefinition for a named option. */
MmResult options_get_definition(const char *name, OptionsDefinition **definition);

/** @brief Gets the C-string value to be displayed by OPTION LIST for the given option. */
MmResult options_get_display_value(const Options *options, OptionsId id, char *svalue);

/** @brief Gets the MMFLOAT value for the given option. */
MmResult options_get_float_value(const Options *options, OptionsId id, MMFLOAT *fvalue);

/** @brief Gets the MMINTEGER value for the given option. */
MmResult options_get_integer_value(const Options *options, OptionsId id, MMINTEGER *ivalue);

/** @brief Gets the C-string value for the given option. */
MmResult options_get_string_value(const Options *options, OptionsId id, char *svalue);

/** @brief Does the given option have its default value? */
bool options_has_default_value(const Options *options, OptionsId id);

/** @brief Loads persistent options from a file. */
MmResult options_load(Options *options, const char *filename, OPTIONS_WARNING_CB warning_cb);

/** @brief Saves persistent options to a file. */
MmResult options_save(const Options *options, const char *filename);

/** @brief Sets the value for the given option from an MMFLOAT. */
MmResult options_set_float_value(Options *options, OptionsId id, MMFLOAT fvalue);

/** @brief Sets the value for the given option from an MMINTEGER. */
MmResult options_set_integer_value(Options *options, OptionsId id, MMINTEGER ivalue);

/** @brief Sets the value for the given option from a C-string. */
MmResult options_set_string_value(Options *options, OptionsId id, const char *svalue);

/**
 * Gets the OptionsSimulate enum value corresponding to a string, or -1 if unmatched.
 */
int options_simulate_from_string(const char *s);

/**
 * Gets the OptionsSimulate string value corresponding to an enum value.
 */
const char *options_simulate_to_string(OptionsSimulate simulate);

#endif // #if !defined(MMB4L_OPTIONS_H)
