/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmdline.c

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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include "cmdline.h"
#include "cstring.h"
#include "error.h"
#include "features.h"
#include "file.h"
#include "logger.h"
#include "options.h"
#include "parse.h"
#include "path.h"
#include "utility.h"
#include "../Version.h"

#if defined(__APPLE__)
#define MM_HELP_HOST "MacOS (MMB4M)"
#else
#define MM_HELP_HOST "Linux (MMB4M)"
#endif

static int is_prefix(const char *pre, const char *str) {
    return strncmp(pre, str, strlen(pre)) == 0;
}

static int is_valid_log_level(const char *s) {
    const LoggerLevel level = logger_level_from_string(s);
    return level >= kLoggerLevelDebug
            && level <= kLoggerLevelNone
            && level != kLoggerLevelFatal;
}

/** Is there this program, as RUN would look for it in the directory MMBasic starts in? */
static bool is_program(const char *directory, const char *name) {
    static const char *const extensions[] = { "", ".bas", ".BAS", ".Bas" };
    const bool relative = *directory && !file_is_absolute(name) && *name != '~';
    for (size_t i = 0; i < sizeof(extensions) / sizeof(extensions[0]); ++i) {
        char tmp[PATH_MAX];
        char path[PATH_MAX];
        const int n = snprintf(tmp, sizeof(tmp), "%s%s%s%s", relative ? directory : "",
                               relative ? "/" : "", name, extensions[i]);
        if (n < 0 || n >= (int) sizeof(tmp)) return false;
        if (SUCCEEDED(path_munge(tmp, path, sizeof(path))) && path_is_regular(path)) return true;
    }
    return false;
}

/**
 * The first argument, which names the program: a name with a space or a comma
 * in it is one name if there is such a file, and "file,text" is MMBasic for
 * Windows' way to give a program its arguments. Anything else is as typed.
 */
static MmResult add_program(const char *directory, const char *arg, char *run_cmd, size_t sz) {
    if (*arg == '"' || !strpbrk(arg, " ,")) return cstring_cat(run_cmd, arg, sz);

    char name[INPBUF_SIZE];
    if (FAILED(cstring_cpy(name, arg, sizeof(name)))) return kStringTooLong;
    const char *text = "";
    if (!is_program(directory, name)) {
        char *comma = strchr(name, ',');
        if (!comma) return cstring_cat(run_cmd, arg, sz);
        *comma = '\0';
        if (!is_program(directory, name)) return cstring_cat(run_cmd, arg, sz);
        text = comma + 1;
        const size_t len = strlen(text);
        if (len > 1 && *text == '"' && text[len - 1] == '"') {
            name[text - name + len - 1] = '\0';
            text++;
        }
    }
    if (FAILED(cstring_cat(run_cmd, "\"", sz)) || FAILED(cstring_cat(run_cmd, name, sz))
            || FAILED(cstring_cat(run_cmd, "\"", sz)) || FAILED(cstring_cat(run_cmd, *text ? " " : "", sz))) {
        return kStringTooLong;
    }
    return cstring_cat(run_cmd, text, sz);
}

MmResult cmdline_parse(int argc, const char *argv[], CmdLineArgs *out) {

    // TODO: should perhaps be rewritten to use getopt().

    out->simulate = kSimulateMmb4l;
    memset(out, 0, sizeof(CmdLineArgs));
    out->show_prompt = 255;

    // The first argument may be a device to simulate.
    int i = 1;
    if (argc >= 2) {
        const int s = options_simulate_from_string(argv[i]);
        if (s != -1) {
            out->simulate = (OptionsSimulate) s;
            i++;
        }
    }

    // Looking for flags.
    for (; i < argc && argv[i][0] == '-'; ++i) {
        if (strcmp(argv[i], "-d") == 0 || strcmp(argv[i], "--directory") == 0) {
            if (i == argc - 1) return kInvalidCommandLine;
            if (FAILED(cstring_cpy(out->directory, argv[++i], STRINGSIZE))) return kStringTooLong;
        } else if (is_prefix("-d=", argv[i])) {
            if (FAILED(cstring_cpy(out->directory, argv[i] + strlen("-d="), STRINGSIZE)))
                return kStringTooLong;
        } else if (is_prefix("--directory=", argv[i])) {
            if (FAILED(cstring_cpy(out->directory, argv[i] + strlen("--directory="), STRINGSIZE)))
                return kStringTooLong;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            out->help = 1;
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                if (FAILED(cstring_cpy(out->help_topic, argv[++i], sizeof(out->help_topic)))) return kStringTooLong;
            }
        } else if (strcmp(argv[i], "-i") == 0 || strcmp(argv[i], "--interactive") == 0) {
            out->show_prompt = 1;
        } else if (strcmp(argv[i], "-l") == 0 || strcmp(argv[i], "--log") == 0) {
            if (i == argc - 1) return kInvalidCommandLine;
            if (FAILED(cstring_cpy(out->log, argv[++i], sizeof(out->log)))) return kStringTooLong;
            if (!is_valid_log_level(out->log)) {
                return mmresult_ex(kInvalidValue, "Invalid log level: %s", out->log);
            }
        } else if (is_prefix("-l=", argv[i])) {
            if (FAILED(cstring_cpy(out->log, argv[i] + strlen("-l="), sizeof(out->log))))
                return kStringTooLong;
            if (!is_valid_log_level(out->log)) {
                return mmresult_ex(kInvalidValue, "Invalid log level: %s", out->log);
            }
        } else if (is_prefix("--log=", argv[i])) {
            if (FAILED(cstring_cpy(out->log, argv[i] + strlen("--log="), sizeof(out->log))))
                return kStringTooLong;
            if (!is_valid_log_level(out->log)) {
                return mmresult_ex(kInvalidValue, "Invalid log level: %s", out->log);
            }
        } else if (strcmp(argv[i], "-s") == 0 || strcmp(argv[i], "--simulate") == 0) {
            if (i == argc - 1) return kInvalidCommandLine;
            const int s = options_simulate_from_string(argv[++i]);
            if (s == -1) return kUnknownDevice;
            out->simulate = (OptionsSimulate) s;
        } else if (is_prefix("-s=", argv[i])) {
            const int s = options_simulate_from_string(argv[i] + strlen("-s="));
            if (s == -1) return kUnknownDevice;
            out->simulate = (OptionsSimulate) s;
        } else if (is_prefix("--simulate=", argv[i])) {
            const int s = options_simulate_from_string(argv[i] + strlen("--simulate="));
            if (s == -1) return kUnknownDevice;
            out->simulate = (OptionsSimulate) s;
        } else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--version") == 0) {
            out->version = 1;
        } else {
            return kInvalidCommandLine;
        }
    }

    cstring_unquote(out->directory);

    // Any remaining arguments are the program to RUN.
    // We convert them into the prompt * syntax ...
    const size_t buf_sz = sizeof(out->run_cmd);
    if (i < argc) {
        MmResult result = cstring_cat(out->run_cmd, "*", buf_sz);

        for (const int first = i; i < argc; ++i) {
            result = (i == first) ? add_program(out->directory, argv[i], out->run_cmd, buf_sz)
                                  : cstring_cat(out->run_cmd, argv[i], buf_sz);
            result = cstring_cat(out->run_cmd, " ", buf_sz);
        }

        if (FAILED(result)) return kStringTooLong;

        // ... and then transform that into the RUN syntax.
        ON_FAILURE_RETURN(parse_transform_input_buffer(out->run_cmd));
    }

    if (out->show_prompt == 255) out->show_prompt = (out->run_cmd[0] == '\0');

    return kOk;
}

/** Colours only for a person: not into a file or a pipe, and not with NO_COLOR set. */
static bool help_in_colour(void) {
    const char *no_color = getenv("NO_COLOR");
    const char *term = getenv("TERM");
    return isatty(STDOUT_FILENO) && !(no_color && *no_color) && !(term && strcmp(term, "dumb") == 0);
}

static void help_heading(const char *text) {
    printf(help_in_colour() ? "\033[1m%s\033[0m\n" : "%s\n", text);
}

/** A line of the help: what to type, with what is to be filled in as <this>, and what it does. */
static void help_line(const char *type, const char *text) {
    const bool colour = help_in_colour();
    printf("  ");
    for (const char *p = type; *p; ) {
        const bool filled_in = *p == '<';
        const char *end = filled_in ? strchr(p, '>') + 1 : p + strcspn(p, "<");
        if (colour) printf(filled_in ? "\033[32m" : "\033[36m");
        printf("%.*s", (int) (end - p), p);
        if (colour) printf("\033[0m");
        p = end;
    }
    if (*text) printf("%*s%s", max(26 - (int) strlen(type), 2), "", text);
    printf("\n");
}

static void help_overview(void) {
    char title[64];
    snprintf(title, sizeof(title), "MMBasic for %s %d.%d.%d", MM_HELP_HOST, MM_MAJOR, MM_MINOR, MM_MICRO);
    help_heading(title);
    printf("Runs BASIC programs for the PicoMite and the Colour Maximite 2, and your own.\n\n");
    help_line("mmbasic", "Opens MMBasic at its prompt.");
    help_line("mmbasic <prog.bas>", "Runs a program and exits.");
    help_line("mmbasic <prog.bas> <a b>", "The same, with a b in MM.CMDLINE$.");
    help_line("mmbasic --help <topic>", "More about a topic, see below.");
    printf("\n");
    help_heading("Options");
    help_line("-i, --interactive", "Stay at the prompt when the program ends.");
    help_line("-s, --simulate <device>", "Run as another machine, such as CMM2.");
    help_line("-d, --directory <path>", "Start in this folder.");
    help_line("-l, --log <level>", "Write a log: Debug, Info, Warning, Error, None.");
    help_line("-v, --version", "Version and copyright.");
    help_line("-h, --help <topic>", "This help, or the one on a topic.");
    printf("\n");
    help_heading("Topics");
    help_line("mmbasic --help devices", "The machines for -s, and what each brings.");
    help_line("mmbasic --help prompt", "The first steps at the prompt.");
    help_line("mmbasic --help run", "Arguments, exit codes, programs as commands.");
    help_line("mmbasic --help files", "Where your settings, drives and log are.");
    printf("\nEverything else: https://github.com/TomSchimana/mmb4m\n");
}

/** Every device -s knows, by the last of its names in options_simulate_map, so one added there shows here. */
static void help_devices(void) {
    static const struct {
        OptionsSimulate device;
        const char *text;
    } texts[] = {
        { kSimulateMmb4m, "MMBasic for MacOS, what you get without -s on a Mac." },
        { kSimulateMmb4l, "MMBasic for Linux, what you get without -s on Linux." },
        { kSimulateMmb4w, "MMBasic for Windows: MODE and PAGE." },
        { kSimulateCmm2, "Colour Maximite 2: MODE, PAGE, FRAMEBUFFER." },
        { kSimulatePicocalc, "PicoCalc: its screen, FRAMEBUFFER." },
        { kSimulatePicomiteVga, "PicoMite with VGA: MODE, FRAMEBUFFER." },
        { kSimulatePicomiteHdmi, "PicoMite with HDMI: MODE, RESOLUTION, FRAMEBUFFER." },
        { kSimulatePicomiteVgaUsb, "PicoMite with VGA and USB: MODE, FRAMEBUFFER." },
        { kSimulateGamemite, "Game*Mite: its screen, its buttons on a controller." },
    };
    help_heading("mmbasic --help devices: the machines for -s");
    printf("A program that calculates, prints or works with files needs no -s. One that uses\n"
           "the screen with MODE, PAGE or FRAMEBUFFER needs the machine it was written for.\n\n");
    for (const NameOrdinalPair *e = options_simulate_map; e->name; ++e) {
        if (e->ordinal == kSimulateUnspecified) continue;
        if (e[1].name && e[1].ordinal == e->ordinal) continue;
        const char *text = "";
        for (size_t i = 0; i < sizeof(texts) / sizeof(texts[0]); ++i) {
            if ((int) texts[i].device == e->ordinal) text = texts[i].text;
        }
        char type[64];
        snprintf(type, sizeof(type), "-s %s", e->name);
        help_line(type, text);
    }
    printf("\n");
    help_heading("Example");
    help_line("mmbasic -s CMM2 <prog.bas>", "");
}

static void help_prompt(void) {
    help_heading("mmbasic --help prompt: the first steps\n");
    help_line("EDIT \"hello.bas\"", "Write a program. F2 saves and runs it, F1 saves.");
    help_line("RUN \"hello.bas\"", "Run it. Ctrl-C stops it.");
    help_line("FILES", "The files of the folder.");
    help_line("CHDIR \"games\"", "Go to another folder.");
    help_line("FM", "The file manager.");
    help_line("PRINT 3 * 4", "Calculate. 3 * 4 alone does it too.");
    help_line("!ls", "A command of the shell.");
    help_line("OPTION LIST", "The options you have set.");
    help_line("QUIT", "Leave MMBasic.");
}

static void help_run(void) {
    help_heading("mmbasic --help run: programs from the shell\n");
    help_line("mmbasic <prog.bas>", "Runs it and exits. The .bas may be left out.");
    help_line("mmbasic \"my game.bas\"", "A name with a space goes in quotes.");
    help_line("mmbasic <prog.bas> <a b>", "The program finds a b in MM.CMDLINE$.");
    help_line("mmbasic -i <prog.bas>", "Stays at the prompt afterwards.");
    printf("\n");
    help_heading("Exit code");
    help_line("0", "The program has ended, or END.");
    help_line("n", "END n.");
    help_line("1", "It stopped with an error.");
    printf("\n");
    help_heading("A program as a command");
    printf("  With #! and the full path of mmbasic as its first line, and chmod +x, it\n"
           "  starts by its name.\n");
}

static void help_files(void) {
    help_heading("mmbasic --help files: where things are\n");
    help_line("~/.config/mmbasic", "MMBasic's folder, or under $XDG_CONFIG_HOME, or");
    help_line("", "~/.mmbasic if you have that. In it are:");
    help_line("  mmbasic.options", "the options you have set,");
    help_line("  mmbasic.history", "what you typed at the prompt,");
    help_line("  AUTORUN.BAS", "runs at the start after OPTION AUTORUN ON,");
    help_line("  A, B, C", "the drives A:/, B:/ and C:/,");
    help_line("  mmb4l.log", "the log, only with -l.");
}

static const struct {
    const char *name;
    void (*print)(void);
} help_topics[] = {
    { "devices", help_devices },
    { "prompt", help_prompt },
    { "run", help_run },
    { "files", help_files },
};

bool cmdline_print_help(const char *topic) {
    if (!*topic) {
        help_overview();
        return true;
    }
    for (size_t i = 0; i < sizeof(help_topics) / sizeof(help_topics[0]); ++i) {
        if (strcasecmp(topic, help_topics[i].name) == 0) {
            help_topics[i].print();
            return true;
        }
    }
    printf("There is no help on %s.\n\n", topic);
    help_overview();
    return false;
}

void cmdline_print_usage(void) {
    fprintf(stderr, "Usage: mmbasic [options] [prog.bas [arguments]]\n");
    fprintf(stderr, "mmbasic --help shows the options, mmbasic --help devices the machines for -s.\n");
}
