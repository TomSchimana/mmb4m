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
#include <ctype.h>
#include <unistd.h>

#include "audio_speech.h"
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
#include "../third_party/picotts/speech.h"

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

static const char *const option_names[] = {
    "--interactive", "--simulate", "--directory", "--log", "--status", "--version", "--help", NULL
};

/** How many letters are to be added, left out, changed or swapped with the next to get from one word to the other. */
static int word_distance(const char *a, const char *b) {
    int d[32][32];
    const int la = (int) strlen(a), lb = (int) strlen(b);
    if (la > 31 || lb > 31) return 99;
#define SAME(x, y)  (tolower((unsigned char) (x)) == tolower((unsigned char) (y)))
    for (int i = 0; i <= la; ++i) {
        for (int j = 0; j <= lb; ++j) {
            if (i == 0 || j == 0) {
                d[i][j] = i + j;
                continue;
            }
            d[i][j] = min(min(d[i - 1][j], d[i][j - 1]) + 1, d[i - 1][j - 1] + !SAME(a[i - 1], b[j - 1]));
            if (i > 1 && j > 1 && SAME(a[i - 1], b[j - 2]) && SAME(a[i - 2], b[j - 1])) {
                d[i][j] = min(d[i][j], d[i - 2][j - 2] + 1);
            }
        }
    }
#undef SAME
    return d[la][lb];
}

/** Writes ". Did you mean ...?" with the names that begin so, or else the nearest; "." when none is near. */
static void did_you_mean(const char *word, const char *const *names, char *buf, size_t sz) {
    const size_t len = strlen(word);
    const char *found[4];
    size_t count = 0;
    for (const char *const *n = names; *n && len >= 3; ++n) {
        if (strncasecmp(word, *n, len) == 0 && count < 4) found[count++] = *n;
    }
    if (count == 0 && len >= 3) {
        int best = 3;
        for (const char *const *n = names; *n; ++n) {
            const int distance = word_distance(word, *n);
            if (distance < best) {
                best = distance;
                found[0] = *n;
                count = 1;
            }
        }
    }
    snprintf(buf, sz, count ? ". Did you mean " : ".");
    for (size_t i = 0; i < count; ++i) {
        const size_t used = strlen(buf);
        snprintf(buf + used, sz - used, "%s%s", found[i],
                 i + 1 == count ? "?" : i + 2 == count ? " or " : ", ");
    }
}

/** The devices -s knows, each by the last of its names in options_simulate_map. */
static const char *const *device_names(void) {
    static const char *names[32];
    size_t count = 0;
    for (const NameOrdinalPair *e = options_simulate_map; e->name; ++e) {
        if (e->ordinal == kSimulateUnspecified || (e[1].name && e[1].ordinal == e->ordinal)) continue;
        if (count + 1 < sizeof(names) / sizeof(names[0])) names[count++] = e->name;
    }
    names[count] = NULL;
    return names;
}

/** Notes which option was wrong, for cmdline_print_error(). */
#define wrong(out, option, result, ...)  ((out)->wrong = (option), mmresult_ex((result), __VA_ARGS__))

static MmResult wrong_level(CmdLineArgs *out) {
    if (!*out->log) return wrong(out, 'l', kInvalidValue, "-l needs a level.");
    return wrong(out, 'l', kInvalidValue, "there is no log level called %s.", out->log);
}

static MmResult wrong_device(CmdLineArgs *out, const char *name) {
    if (!*name) return wrong(out, 's', kUnknownDevice, "-s needs the name of a machine.");
    char meant[STRINGSIZE];
    did_you_mean(name, device_names(), meant, sizeof(meant));
    return wrong(out, 's', kUnknownDevice, "there is no machine called %.64s%s", name, meant);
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
            if (i == argc - 1) return wrong(out, 'd', kInvalidCommandLine, "%s needs a folder.", argv[i]);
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
            if (i == argc - 1) return wrong(out, 'l', kInvalidCommandLine, "%s needs a level.", argv[i]);
            if (FAILED(cstring_cpy(out->log, argv[++i], sizeof(out->log)))) return kStringTooLong;
            if (!is_valid_log_level(out->log)) {
                return wrong_level(out);
            }
        } else if (is_prefix("-l=", argv[i])) {
            if (FAILED(cstring_cpy(out->log, argv[i] + strlen("-l="), sizeof(out->log))))
                return kStringTooLong;
            if (!is_valid_log_level(out->log)) {
                return wrong_level(out);
            }
        } else if (is_prefix("--log=", argv[i])) {
            if (FAILED(cstring_cpy(out->log, argv[i] + strlen("--log="), sizeof(out->log))))
                return kStringTooLong;
            if (!is_valid_log_level(out->log)) {
                return wrong_level(out);
            }
        } else if (strcmp(argv[i], "-s") == 0 || strcmp(argv[i], "--simulate") == 0) {
            if (i == argc - 1) return wrong(out, 's', kInvalidCommandLine, "%s needs the name of a machine.", argv[i]);
            const int s = options_simulate_from_string(argv[++i]);
            if (s == -1) return wrong_device(out, argv[i]);
            out->simulate = (OptionsSimulate) s;
        } else if (is_prefix("-s=", argv[i])) {
            const int s = options_simulate_from_string(argv[i] + strlen("-s="));
            if (s == -1) return wrong_device(out, argv[i] + strlen("-s="));
            out->simulate = (OptionsSimulate) s;
        } else if (is_prefix("--simulate=", argv[i])) {
            const int s = options_simulate_from_string(argv[i] + strlen("--simulate="));
            if (s == -1) return wrong_device(out, argv[i] + strlen("--simulate="));
            out->simulate = (OptionsSimulate) s;
        } else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--version") == 0) {
            out->version = 1;
        } else if (strcmp(argv[i], "--status") == 0) {
            out->status = 1;
        } else {
            char name[32];
            snprintf(name, sizeof(name), "%.*s", (int) strcspn(argv[i], "="), argv[i]);
            char meant[STRINGSIZE];
            did_you_mean(name, option_names, meant, sizeof(meant));
            return wrong(out, 'o', kInvalidCommandLine, "there is no option %s%s", argv[i], meant);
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

static FILE *help_to;  // stdout, or stderr after a mistake

/** Colours only for a person: not into a file or a pipe, and not with NO_COLOR set. */
static bool help_in_colour(void) {
    const char *no_color = getenv("NO_COLOR");
    const char *term = getenv("TERM");
    return isatty(fileno(help_to)) && !(no_color && *no_color) && !(term && strcmp(term, "dumb") == 0);
}

static void help_heading(const char *text) {
    fprintf(help_to, help_in_colour() ? "\033[1m%s\033[0m\n" : "%s\n", text);
}

static void help_text(const char *text) {
    fprintf(help_to, "%s\n", text);
}

/** A line of the help: what to type, with what is to be filled in as <this>, and what it does. */
static void help_line(const char *type, const char *text) {
    const bool colour = help_in_colour();
    fprintf(help_to, "  ");
    for (const char *p = type; *p; ) {
        const bool filled_in = *p == '<';
        const char *end = filled_in ? strchr(p, '>') + 1 : p + strcspn(p, "<");
        if (colour) fprintf(help_to, filled_in ? "\033[32m" : "\033[36m");
        fprintf(help_to, "%.*s", (int) (end - p), p);
        if (colour) fprintf(help_to, "\033[0m");
        p = end;
    }
    if (*text) fprintf(help_to, "%*s%s", max(26 - (int) strlen(type), 2), "", text);
    fprintf(help_to, "\n");
}

/** Names with commas between them, in lines of up to 80 characters beside what to type. */
static void help_names(const char *type, const char *const *names) {
    char line[80] = "";
    for (; *names; ++names) {
        const size_t used = strlen(line);
        if (used + strlen(*names) + 2 > 52) {
            help_line(type, line);
            type = "";
            line[0] = '\0';
        }
        const size_t now = strlen(line);
        snprintf(line + now, sizeof(line) - now, "%s%s%s", now ? " " : "", *names, names[1] ? "," : "");
    }
    help_line(type, line);
}

static void help_title(const char *what) {
    char title[96];
    snprintf(title, sizeof(title), "MMBasic for %s %d.%d.%d%s", MM_HELP_HOST, MM_MAJOR, MM_MINOR, MM_MICRO, what);
    help_heading(title);
}

static void help_options(void) {
    help_heading("Options");
    help_line("-i, --interactive", "Stay at the prompt when the program ends.");
    help_line("-s, --simulate <device>", "Run as another machine, such as CMM2.");
    help_line("-d, --directory <path>", "Start in this folder.");
    help_line("-l, --log <level>", "Write a log: Debug, Info, Warning, Error, None.");
    help_line("    --status", "What is set, and which editor and folder are used.");
    help_line("-v, --version", "Version and copyright.");
    help_line("-h, --help <topic>", "This help, or the one on a topic.");
}

/** Every device -s knows, so one added to options_simulate_map shows here. */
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
    help_text("A program that calculates, prints or works with files needs no -s. One that uses\n"
              "the screen with MODE, PAGE or FRAMEBUFFER needs the machine it was written for.\n");
    for (const char *const *name = device_names(); *name; ++name) {
        const char *text = "";
        for (size_t i = 0; i < sizeof(texts) / sizeof(texts[0]); ++i) {
            if ((int) texts[i].device == options_simulate_from_string(*name)) text = texts[i].text;
        }
        char type[64];
        snprintf(type, sizeof(type), "-s %s", *name);
        help_line(type, text);
    }
    help_text("");
    help_heading("Example");
    help_line("mmbasic -s CMM2 <prog.bas>", "");
}

static void help_prompt(void) {
    help_line("EDIT \"hello.bas\"", "Write a program. F2 saves and runs it, F1 saves.");
    help_line("RUN \"hello.bas\"", "Run it. Ctrl-C stops it, but does not leave MMBasic.");
    help_line("FILES", "The files of the folder.");
    help_line("CHDIR \"games\"", "Go to another folder. !cd games does it too.");
    help_line("FM", "The file manager.");
    help_line("PRINT 3 * 4", "Calculate. 3 * 4 alone does it too, + 5 goes on.");
    help_line("!ls", "A command of the shell.");
    help_line("Tab", "Completes the name of a file.");
    help_line("OPTION LIST", "The options you have changed. OPTION LIST ALL: all.");
    help_line("QUIT", "Leave MMBasic.");
}

static void help_editor(void) {
    help_text("EDIT opens MMBasic's own editor. Its keys stand at the bottom of the screen.\n");
    help_line("F1", "Save and leave.");
    help_line("F2", "Save and run.");
    help_line("Esc", "Leave without saving.");
    help_text("");
    help_heading("Your own editor, set once at the prompt");
#if defined(__APPLE__)
    help_line("OPTION EDITOR VSCODE", "Visual Studio Code. Run its \"Shell Command: Install");
    help_line("", "'code' command in PATH\" first.");
    help_line("OPTION EDITOR NANO", "The nano of macOS is pico: brew install nano.");
#else
    help_line("OPTION EDITOR VSCODE", "Visual Studio Code.");
    help_line("OPTION EDITOR NANO", "GNU nano.");
#endif
    help_line("OPTION EDITOR INTERNAL", "Back to MMBasic's own.");
    const char *names[32];
    size_t count = 0;
    for (const OptionsEditor *e = options_editors; e->name; ++e) {
        if (count + 1 < sizeof(names) / sizeof(names[0])) names[count++] = e->name;
    }
    names[count] = NULL;
    help_names("Known by name", names);
    help_text("");
    help_heading("Any other, as a command of the shell");
    help_line("OPTION EDITOR \"nvim +${line} ${file}\"", "");
    help_text("\n  With an editor of your own no key runs the program: save, leave, RUN.");
}

static void help_run(void) {
    help_line("mmbasic <prog.bas>", "Runs it and exits. The .bas may be left out.");
    help_line("mmbasic \"my game.bas\"", "A name with a space goes in quotes.");
    help_line("mmbasic <prog.bas> <a b>", "The program finds a b in MM.CMDLINE$.");
    help_line("mmbasic -i <prog.bas>", "Stays at the prompt afterwards.");
    help_text("");
    help_heading("Exit code");
    help_line("0", "The program has ended, or END.");
    help_line("n", "END n.");
    help_line("1", "It stopped with an error.");
    help_text("");
    help_heading("A program as a command");
    help_text("  With #! and the full path of mmbasic as its first line, and chmod +x, it\n"
              "  starts by its name.");
}

/** What nobody can guess, and of the systems' own only what holds for this one. */
static void help_tips(void) {
    help_line("OPTION COMPILE ON", "Loops and calculations run faster from the next RUN.");
    help_line("OPTION AUTORUN ON", "mmbasic starts with AUTORUN.BAS, see --help files.");
    help_line("OPTION AUDIO OFF", "No sound.");
    help_line("OPTION RESET ALL", "Every option as it was at first.");
    help_text("  Set them once at the prompt, they are kept.\n");
#if defined(__APPLE__)
    help_heading("On a Mac");
    help_line("!ls /dev/cu.*", "The serial ports, for OPEN \"/dev/cu...\" AS #1.");
#else
    help_heading("On Linux");
    help_line("!ls /dev/tty[UA]*", "The serial ports, /dev/ttyUSB0 or /dev/ttyACM0. If");
    help_line("", "one is refused, you are not in its group: dialout,");
    help_line("", "on Arch uucp.");
    help_line("SQL", "Needs the SQLite library, on Debian and Ubuntu");
    help_line("", "libsqlite3-0.");
    help_line("Data and data", "Are two files. With -s a program finds either.");
#endif
}

static void help_voices(void) {
    help_text("PLAY TTS speaks English with the voice of SAM. It speaks six languages with the\n"
              "voices of PicoTTS, as the Colour Maximite 2 does. You get them once:\n");
    help_heading("Where they are");
    help_text("  " SPEECH_VOICES_FROM "\n");
    help_heading("Two files for each voice");
    for (int i = 0; i < speech_nvoices; ++i) {
        char files[64];
        snprintf(files, sizeof(files), "%s  %s", speech_voices[i].ta, speech_voices[i].sg);
        char type[64];
        snprintf(type, sizeof(type), "%s, %s", speech_voices[i].country, speech_voices[i].language);
        help_line(type, files);
    }
    help_text("");
    help_heading("Where they go");
    fprintf(help_to, "  %s\n\n", audio_speech_folder());
    help_text("  Unpack the download and copy the files of its folder tts there.\n");
    help_heading("Then");
    help_line("PLAY TTS \"Hello\"", "Speaks with the first voice there is.");
    help_line("PLAY TTS VOICE \"de\"", "Another one, for what follows.");
    help_line("PLAY TTS FILE \"a.txt\"", "Reads a text file out.");
}

static void help_files(void) {
    help_line("~/.config/mmbasic", "MMBasic's folder, or under $XDG_CONFIG_HOME, or");
    help_line("", "~/.mmbasic if you have that. In it are:");
    help_line("  mmbasic.options", "the options you have set,");
    help_line("  mmbasic.history", "what you typed at the prompt,");
    help_line("  AUTORUN.BAS", "runs at the start after OPTION AUTORUN ON,");
    help_line("  A, B, C", "the drives A:/, B:/ and C:/,");
    help_line("  tts", "voices for PLAY TTS, see --help voices,");
    help_line("  mmb4l.log", "the log, only with -l.");
}

static const struct {
    const char *name;
    const char *text;
    void (*print)(void);
} help_topics[] = {
    { "devices", "The machines for -s, and what each brings.", help_devices },
    { "prompt", "The first steps at the prompt.", help_prompt },
    { "editor", "Its keys, and how to use your own editor.", help_editor },
    { "run", "Arguments, exit codes, programs as commands.", help_run },
    { "files", "Where your settings, drives and log are.", help_files },
    { "voices", "Voices for PLAY TTS: where to get them.", help_voices },
    { "tips", "More speed, and what is good to know here.", help_tips },
};
#define HELP_TOPICS  (sizeof(help_topics) / sizeof(help_topics[0]))

static void help_topic_list(void) {
    help_heading("Topics");
    for (size_t i = 0; i < HELP_TOPICS; ++i) {
        char type[64];
        snprintf(type, sizeof(type), "mmbasic --help %s", help_topics[i].name);
        help_line(type, help_topics[i].text);
    }
}

static void help_overview(void) {
    help_title("");
    help_text("Runs BASIC programs for the PicoMite and the Colour Maximite 2, and your own.\n");
    help_line("mmbasic", "Opens MMBasic at its prompt.");
    help_line("mmbasic <prog.bas>", "Runs a program and exits.");
    help_line("mmbasic <prog.bas> <a b>", "The same, with a b in MM.CMDLINE$.");
    help_text("");
    help_options();
    help_text("");
    help_topic_list();
    help_text("\nEverything else: https://github.com/TomSchimana/mmb4m");
}

/** The line that says what was wrong. */
static void help_mistake(const char *text) {
    fprintf(help_to, help_in_colour() ? "\033[1;31mmmbasic:\033[0m %s\n\n" : "mmbasic: %s\n\n", text);
}

bool cmdline_print_help(const char *topic) {
    help_to = stdout;
    if (!*topic) {
        help_overview();
        return true;
    }
    const char *names[HELP_TOPICS + 1] = { NULL };
    for (size_t i = 0; i < HELP_TOPICS; ++i) {
        names[i] = help_topics[i].name;
        if (strcasecmp(topic, help_topics[i].name) == 0) {
            char title[64];
            snprintf(title, sizeof(title), "mmbasic --help %s\n", help_topics[i].name);
            help_heading(title);
            help_topics[i].print();
            return true;
        }
    }
    help_to = stderr;
    char meant[STRINGSIZE], text[STRINGSIZE * 2];
    did_you_mean(topic, names, meant, sizeof(meant));
    snprintf(text, sizeof(text), "there is no help on %s%s", topic, meant);
    help_mistake(text);
    help_topic_list();
    return false;
}

void cmdline_print_error(const CmdLineArgs *args, MmResult result) {
    static const char *const levels[] = { "Debug", "Info", "Warning", "Error", "None", NULL };
    help_to = stderr;
    help_mistake(result == kStringTooLong ? "the command line is too long." : mmresult_to_string(result));
    const char *example = NULL, *topic = NULL;
    switch (args->wrong) {
        case 's':
            help_names("-s <device>", device_names());
            example = "mmbasic -s CMM2 <prog.bas>";
            topic = "mmbasic --help devices";
            break;
        case 'l':
            help_names("-l <level>", levels);
            example = "mmbasic -l Info <prog.bas>";
            topic = "mmbasic --help files";
            break;
        case 'd':
            help_line("-d <path>", "The folder to start in.");
            example = "mmbasic -d ~/basic";
            break;
        case 'o':
            help_options();
            break;
        default:
            break;
    }
    if (example) {
        help_text("");
        help_heading("Example");
        help_line(example, "");
    }
    if (topic) {
        help_text("");
        help_heading("More");
        help_line(topic, "");
    }
}

/** Is the first word of this command a program the shell would find? Writes where, or the word. */
static bool find_command(const char *command, char *where, size_t sz) {
    const size_t len = strcspn(command, " ");
    snprintf(where, sz, "%.*s", (int) len, command);
    if (strchr(where, '/')) return access(where, X_OK) == 0;
    const char *path = getenv("PATH");
    while (path && *path) {
        const size_t n = strcspn(path, ":");
        char file[PATH_MAX];
        snprintf(file, sizeof(file), "%.*s/%.*s", (int) n, path, (int) len, command);
        if (n && path_is_regular(file) && access(file, X_OK) == 0) {
            snprintf(where, sz, "%s", file);
            return true;
        }
        path += n + (path[n] == ':');
    }
    return false;
}

static size_t status_warnings;

static void status_warning(const char *message) {
    if (status_warnings++ == 0) help_heading("In mmbasic.options");
    fprintf(help_to, "  %s\n", message);
}

static void status_editor(const char *editor) {
    char text[PATH_MAX + STRINGSIZE + 32];
    char where[PATH_MAX];
    const char *command = editor;
    for (const OptionsEditor *e = options_editors; e->name; ++e) {
        if (strcasecmp(editor, e->name) == 0) command = e->command;
    }
    if (strcasecmp(editor, "Internal") == 0) {
        snprintf(text, sizeof(text), "MMBasic's own");
    } else if (strcspn(command, "\"'$=~(") < strcspn(command, " ")) {
        snprintf(text, sizeof(text), "%s", editor);  // the shell makes something of its first word
    } else if (find_command(command, where, sizeof(where))) {
        snprintf(text, sizeof(text), "%s, %s", editor, where);
    } else {
        snprintf(text, sizeof(text), "%s, but %s is not found", editor, where);
    }
    help_line("Editor", text);
}

MmResult cmdline_print_status(const CmdLineArgs *args) {
    char folder[PATH_MAX], filename[PATH_MAX], text[PATH_MAX + 32];
    ON_FAILURE_RETURN(file_get_config_dir(folder, sizeof(folder)));
    snprintf(filename, sizeof(filename), "%s", folder);
    ON_FAILURE_RETURN(file_append_path(filename, "mmbasic.options", sizeof(filename)));

    static Options options;
    help_to = stdout;
    help_title(": status");
    help_text("");
    options_init(&options);
    const MmResult result = options_load(&options, filename, status_warning);
    if (FAILED(result) && result != kFileNotFound) return result;
    if (status_warnings) help_text("");

    help_line("System", MM_ARCH);
    const OptionsSimulate device = args->simulate == kSimulateUnspecified ? SIMULATE_HOST : args->simulate;
    for (const char *const *name = device_names(); *name; ++name) {
        if (options_simulate_from_string(*name) == (int) device) help_line("Machine", *name);
    }
    status_editor(options.editor);
    snprintf(text, sizeof(text), "%s%s", folder, path_is_directory(folder) ? "" : ", made at the first start");
    help_line("MMBasic's folder", text);
    const char *voices[8];
    size_t there = 0;
    for (int i = 0; i < speech_nvoices; ++i) {
        if (audio_speech_is_there(&speech_voices[i])) voices[there++] = speech_voices[i].country;
    }
    voices[there] = NULL;
    if (there) help_names("Voices of PLAY TTS", voices);
    else help_line("Voices of PLAY TTS", "SAM. More: mmbasic --help voices");
    const char *mmdir = getenv("MMDIR");
    if (*args->directory || (mmdir && *mmdir)) help_line("Starts in", *args->directory ? args->directory : mmdir);

    help_text("");
    help_heading("Options you have changed");
    size_t count = 0;
    for (const OptionsDefinition *def = options_definitions; def->name; ++def) {
        if (options_has_default_value(&options, def->id)) continue;
        char type[64], value[STRINGSIZE];
        ON_FAILURE_RETURN(options_get_display_value(&options, def->id, value));
        snprintf(type, sizeof(type), "%s", def->name);
        help_line(type, value);
        count++;
    }
    if (count == 0) help_text("  None.");
    help_text("");
    help_line("OPTION LIST ALL", "Shows all of them at the prompt.");
    help_line("mmbasic --help tips", "Which are worth a look.");
    return kOk;
}
