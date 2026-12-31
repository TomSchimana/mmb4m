/*-*****************************************************************************

MMBasic for Linux (MMB4L)

main.c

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
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>
#if defined(__ANDROID__)
#include <SDL_opengles2.h>
#endif

#if defined(__ANDROID__)
#include "android.h"
#endif

#include "common/audio.h"
#include "common/cmdline.h"
#include "common/console.h"
#include "common/cstring.h"
#include "common/display.h"
#include "common/exit_codes.h"
#include "common/features.h"
#include "common/file.h"
#include "common/gif.h"
#include "common/interrupt.h"
#include "common/keyboard.h"
#include "common/keybuf.h"
#include "common/logger.h"
#include "common/mmb4l.h"
#include "common/mmtime.h"
#include "common/parse.h"
#include "common/path.h"
#include "common/pointer.h"
#include "common/screen_keyboard.h"
#include "common/program.h"
#include "commands/cmd_fm.h"
#include "commands/cmd_frame.h"
#include "common/prompt.h"
#include "common/streamio.h"
#include "common/utility.h"
#include "common/watchdog.h"
#include "common/web.h"
#include "core/maths.h"
#include "core/thread.h"
#include "core/tokentbl.h"

#define MM_VERSION_STR  xstringify(MM_MAJOR) "." xstringify(MM_MINOR) "." xstringify(MM_MICRO)
__attribute__((used)) static const char version[] = "@(#) MMB4M v" MM_VERSION_STR " " __DATE__ " " __TIME__;

// global variables used in MMBasic but must be maintained outside of the
// interpreter
ErrorState mmb_normal_error_state;
ErrorState *mmb_error_state_ptr = &mmb_normal_error_state;
Options mmb_options;
Features mmb_features;
char *OnKeyGOSUB;
char *CFunctionFlash, *CFunctionLibrary;

CmdLineArgs mmb_args = { 0 };

void IntHandler(int signo);
void dump_token_table(const struct s_tokentbl* tbl);

/**
 * If 'true' then RUN program specified by 'mmb_args.run_cmd'.
 * Only used within main() but cannot be a local variable (on the stack)
 * because after a longjmp() it would be restored to its value when
 * setjmp() was called - this is undesireable.
 */
static bool run_flag;

MmResult get_name_and_version(char *buf, size_t buf_sz) {
    // Upstream reads a micro below 100 as an alpha and spells the version
    // '0.8-alpha.1'. That is MMB4L's release scheme. MMB4M numbers its own
    // releases plainly, so the three parts are printed as they are.
    (void) snprintf(
        buf,
        buf_sz,
        "MMBasic for %s v%d.%d.%d",
        MM_ARCH,
        MM_MAJOR,
        MM_MINOR,
        MM_MICRO);
    return kOk;
}

static MmResult get_banner(char *buf, size_t buf_sz) {
    ON_FAILURE_RETURN(get_name_and_version(buf, buf_sz));
    return SUCCEEDED(cstring_cat(buf, "\r\n" COPYRIGHT, buf_sz)) ? kOk : kStringTooLong;
}

static void init_mmbasic_config_dir() {
    // LOG_FN_ENTRY();

    char config_dir[PATH_MAX] = { '\0' };
    MmResult result = file_get_config_dir(config_dir, PATH_MAX);
    ON_FAILURE_GOTO(result, error);
    result = path_mkdir(config_dir);
    ON_FAILURE_GOTO(result, error);
#if !defined(_WIN32)
    for (const char *letter = PATH_DRIVES; *letter; ++letter) {
        // Without them MMBasic still runs, and a program that uses one says so.
        if (SUCCEEDED(path_get_drive(*letter, config_dir, PATH_MAX))) (void) path_mkdir(config_dir);
    }
#endif

    RETURN_VOID();

error:
    fprintf(
        stderr,
        "\nFailed to create directory '%s': %s\n",
        config_dir,
        mmresult_to_string(result));
    exit(EX_FAIL);
}

static void init_options_cb(const char *msg) {
    static int count = 0;

    if (strcmp(msg, "END") == 0) {
        if (count > 0) display_puts("\r\n");
        return;
    }

    if (count == 0) {
        display_puts("Warnings in '");
        display_puts(options_filename);
        display_puts("':\r\n");
    }

    display_puts(msg);
    display_puts("\r\n");

    count++;
}

static void init_options() {
    // LOG_FN_ENTRY();

    char filename[PATH_MAX] = { '\0' };
    MmResult result = file_get_config_dir(filename, sizeof(filename));
    ON_FAILURE_GOTO(result, error);
    result = file_append_path(filename, "mmbasic.options", sizeof(filename));
    ON_FAILURE_GOTO(result, error);
    result = path_get_canonical(filename, options_filename, sizeof(options_filename));
    ON_FAILURE_GOTO(result, error);

    // options_init() stomps over `logger_min_level` with its own default,
    // or any "Log = " read from the options file (there shouldn't be one
    // as it is a transient option, but best to be defensive). To handle
    // this make a backup of the value to restore after the call.
    LoggerLevel old_logger_level = logger_min_level;

    options_init(&mmb_options);

    result = options_load(&mmb_options, options_filename, init_options_cb);
    switch (result) {
        case kOk:
            // Options loaded, but may still have output warnings.
            break;
        case kFileNotFound:
            // Ignore and use default options.
            break;
        default:
            goto error;
    }
    init_options_cb("END");

    // Resore logger_min_level and ensure mmb_options.log is consistent.
    logger_min_level = old_logger_level;
    mmb_options.log = logger_min_level;

    RETURN_VOID();

error:
    fprintf(stderr, "\nFailed to load options: %s\n", mmresult_to_string(result));
    exit(EX_FAIL);
}

void set_start_directory() {
    // if (is_android()) {
    //     snprintf(mmb_args.directory, STRINGSIZE, "%s", android_path());
    // }

    if (mmb_args.directory[0] == '\0') {
        char *MMDIR = getenv("MMDIR");
        if (MMDIR) {
            snprintf(mmb_args.directory, STRINGSIZE, "%s", MMDIR);
            mmb_args.directory[MAXSTRLEN] = '\0';
        }
    }
    char *p = mmb_args.directory;
    cstring_unquote(p);
    if (p[0] == '\0') return;

    MmResult result = file_chdir(p);
    if (FAILED(result)) {
        display_puts("Error: could not set starting directory '");
        display_puts(p);
        display_puts("'.\r\n");
        display_puts(mmresult_to_string(result));
        display_puts(".\r\n");
        display_puts("\r\n");
    }
}

static void reset_console_title() {
    char title[STRINGSIZE + 10];
    sprintf(title, "MMBasic - %s", CurrentFile[0] == '\0' ? "Untitled" : CurrentFile);
    console_set_title(title, false);
}

/**
 * OPTION AUTORUN ON, as on the CMM2 V8: started without a program, MMBasic
 * runs AUTORUN.BAS from its own directory, as a board does at power-up,
 * without echoing the command; the prompt follows its end.
 *
 * @return  true if there is one, then mmb_args.run_cmd runs it.
 */
static bool prepare_autorun(void) {
    if (!mmb_options.autorun) return false;
    char path[PATH_MAX] = { '\0' };
    FileInfo info;
    if (SUCCEEDED(file_get_config_dir(path, sizeof(path)))
            && SUCCEEDED(file_append_path(path, "AUTORUN.BAS", sizeof(path)))
            && SUCCEEDED(file_info(path, &info)) && info.exists
            && info.type == kFileTypeRegularFile
            && !strchr(path, '"')  // a RUN "..." cannot name it
            && snprintf(mmb_args.run_cmd, sizeof(mmb_args.run_cmd), "RUN \"%s\"", path)
                    < (int) sizeof(mmb_args.run_cmd)) {
        return true;
    }
    mmb_args.run_cmd[0] = '\0';
    return false;
}

/** The directory MMBasic was started in, or that of -d and MMDIR. */
static char start_directory[PATH_MAX];

/** ON ERROR RESTART: set by an error, until the main loop has started again. */
static bool restart_flag = false;

/** As a board that is reset: MMBasic starts afresh, and what happens then is OPTION AUTORUN's to say. */
static void prepare_restart(void) {
    restart_flag = prepare_autorun();
    if (restart_flag) mmb_state.exiting = false;
    if (*start_directory) ON_FAILURE_LOG(file_chdir(start_directory));
    ON_FAILURE_LOG(ClearRuntime());
    memset(ProgMemory, 0, 4);
    nextstmt = NULL;
}

/** Handle return via longjmp(). */
void longjmp_handler(int jmp_state) {
    display_redirect = NULL;  // a break in LIST ALL #n
    (void) display_print_mode(0);  // an end inside PRINT @(x, y, 2) leaves it set
    graphics_merge_stop();
    gif_stop();
    web_statement_end();
    if (jmp_state != JMP_BREAK) graphics_y_up = false;  // CONTINUE goes on with it
    const bool had_threads = thread_active;
    if (jmp_state == JMP_ERROR || jmp_state == JMP_BREAK) thread_note_state();
    thread_end_all();
    if (jmp_state != JMP_RESTART) watchdog_program_end();
    struct_write_back_count = 0;  // an END or a break in a command that had some

    if (mmb_args.show_prompt) {
        if (mmb_options.console == kScreen) {
            // Ensure we have a visible prompt
            ON_FAILURE_EXIT(graphics_surface_write(GRAPHICS_SURFACE_DEFAULT));
        }
        ON_FAILURE_EXIT(console_show_cursor(true));
        ON_FAILURE_EXIT(console_reset());
        int cursor_x = -1, cursor_y = -1;
        ON_FAILURE_EXIT(display_get_cursor_pos(false, &cursor_x, &cursor_y));
        if (cursor_x > 0) ON_FAILURE_EXIT(display_puts("\r\n"));
    }

    audio_term();
    keyword_device = kSimulateUnspecified;  // an error inside RUN's loading

    switch (jmp_state) {
        case JMP_BREAK:
            fm_cancel_return();
            thread_show_state();
            mmb_state.exit_code = EX_BREAK;
            mmb_state.exiting = !mmb_args.show_prompt;
            break;

        case JMP_END:
            // As on the PicoMite and the CMM2: the end of a program closes its files.
            ON_FAILURE_LOG(streamio_close_all());
            // Without a prompt the program ends MMBasic, unless END cmd$ left a command.
            mmb_state.exiting = !mmb_args.show_prompt && !*mmb_end_command
                    && !fm_return_pending();
            break;

        case JMP_ERROR:
            display_puts(mmb_error_state_ptr->message);
            display_puts("\r\n");
            thread_show_state();
            mmb_state.exit_code = error_to_exit_code(mmb_error_state_ptr->code);
            fm_program_error(mmb_error_state_ptr->message);
            mmb_state.exiting = !mmb_args.show_prompt && !fm_return_pending();
            if (mmb_normal_error_state.restart) {
                prepare_restart();
                watchdog_note_start(kStartRestart);
            }
            break;

        case JMP_NEW:
            mmb_state.exit_code = EX_OK; // Probably not necessary.
            break;

        case JMP_QUIT:
            mmb_state.exiting = true;
            break;

        case JMP_RESTART:
            if (watchdog_fired()) display_puts("Watchdog timeout\r\n");
            fm_cancel_return();
            ON_FAILURE_LOG(streamio_close_all());
            ON_FAILURE_LOG(error_init(&mmb_normal_error_state));
            // A program that hung and is not run again has failed.
            mmb_state.exit_code = watchdog_fired() ? EX_FAIL : EX_OK;
            mmb_state.exiting = !mmb_args.show_prompt;
            prepare_restart();
            if (restart_flag) mmb_state.exit_code = EX_OK;
            break;

        default:
            fprintf(stderr, "Unexpected return value from setjmp()");
            mmb_state.exit_code = EX_FAIL;
            mmb_state.exiting = true;
            break;
    }

    // if (mmb_state.exiting) return;

    ContinuePoint = nextstmt;  // In case the user wants to use the continue command
    // fixed in PicoMite fabae0a
    // And its level: a break in a SUB goes on in it (the prompt runs at 0).
    // A stop inside a FUNCTION or an EXECUTE, deeper than RUN started the
    // program, cannot go on: the ExecuteProgram() that ran its body is
    // gone, and its END FUNCTION would end the prompt's run without a word.
    ContinueLocalIndex = LocalIndex;
    if (ExecDepth > RunDepth || had_threads) ContinuePoint = NULL;
    RunDepth = 1;
    // fixed in PicoMite 74f8f23
    // Every way a program ends comes here (running off its end too, through the
    // END the loader appends), so its ON ERROR IGNORE or SKIP does not stay in
    // force at the prompt, nor one an interrupt routine set; CONTINUE gives the
    // program's back. And a jump out of a FUNCTION leaves no depth behind.
    ContinueErrorSkip = mmb_normal_error_state.skip;
    ContinueErrorSkipDepth = mmb_normal_error_state.skip_depth;
    mmb_normal_error_state.skip = 0;
    mmb_error_state_ptr->skip = 0;
    ExecDepth = 0;
    *tknbuf = 0;               // we do not want to run whatever is in the token buffer
    memset(inpbuf, 0, INPBUF_SIZE);

    reset_console_title();
}

/**
 * An expression typed on its own at the prompt is version 8's CALC, one that starts with an operator
 * goes on from the last answer: "2 + 3", then "* 4". "*name" stays RUN, also for a file called "4".
 * What starts with a name, and what follows a colon, is left to tokenise().
 */
static MmResult prompt_implied_calc(char *input) {
    const char *p = input;
    while (isspace(*p)) p++;
    const bool star = *p == '*' && (isdigit(p[1]) || strchr(".( ", p[1]) != NULL) && p[1] != '\0';
    if (star && p[1] != '(') {
        char name[STRINGSIZE] = { '\0' };
        char path[STRINGSIZE] = { '\0' };
        sscanf(p + 1, " %255[^ ]", name);
        if (!isdigit(*name) && *name != '.' && *name != '(') return kOk;
        if (SUCCEEDED(program_get_bas_file(name, path)) && path_exists(path)) return kOk;
    }
    bool number = isdigit(*p) || (*p == '.' && isdigit(p[1]));
    if (number) {
        // A number before a command is a line number, which the prompt drops.
        const char *q = p;
        while (isdigit(*q)) q++;
        if (*q == ' ') {
            while (*q == ' ') q++;
            if ((isnamestart(*q) || *q == '?') && !checkstring(q, "MOD") && !checkstring(q, "AND")
                    && !checkstring(q, "OR") && !checkstring(q, "XOR")) {
                number = false;
            }
        }
    }
    const bool goes_on = star || (*p && strchr("+-/\\^<>", *p) != NULL && strncmp(p, "/*", 2) != 0);
    if (!number && !goes_on && *p != '(') return kOk;

    char line[INPBUF_SIZE];
    const int length = snprintf(line, sizeof(line), "CALC %s%s", goes_on ? "MM.ANSWER" : "", p);
    if (length >= (int) sizeof(line)) return kStringTooLong;
    strcpy(input, line);
    return kOk;
}

static MmResult init_prompt() {
    reset_console_title();
    console_reset();
    console_clear();
    ON_FAILURE_RETURN(console_show_cursor(true));
    char banner[1024];
    ON_FAILURE_RETURN(get_banner(banner, sizeof(banner)));
    ON_FAILURE_RETURN(display_puts(banner));
    ON_FAILURE_RETURN(display_puts("\r\n\r\n"));
    ON_FAILURE_LOG(prompt_restore_history(""));
    return kOk;
}

int android_main(int argc, char* argv[]) {
    LOG_INFO("Wooga Wooga Wooga");
#if defined(__ANDROID__)
    if (SDL_Init(SDL_INIT_VIDEO) < 0) {
        LOG_INFO("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }

    SDL_Window* window = SDL_CreateWindow("SDL2 Android App",
        SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
        800, 600, SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN);

    if (!window) {
        LOG_INFO("SDL_CreateWindow failed: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_GLContext context = SDL_GL_CreateContext(window);
    if (!context) {
        LOG_INFO("SDL_GL_CreateContext failed: %s", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    bool running = true;
    SDL_Event event;

    while (running) {
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                running = false;
            }
        }

        // Clear screen with blue color
        glClearColor(0.0f, 0.2f, 0.4f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        SDL_GL_SwapWindow(window);
        SDL_Delay(16); // ~60 FPS
    }

    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
#endif
    return 0;
}

static void handle_exit(void) {
    LOG_INFO("goodbye!");
    // The keyboard thread ends before the libraries are unloaded.
    keybuf_term();
    // So does the thread that times the background tasks.
    perform_background_tasks_term();
    frame_reset();  // a FRAME may have left the cursor hidden
    ON_FAILURE_LOG(console_term());
}

MmResult init_log() {
    if (mmb_args.log[0] == '\0') {
        ON_FAILURE_RETURN(logger_set_min_level(LOGGER_DEFAULT_LEVEL));
    } else {
        // Shouldn't fail as value already validated in cmdline_parse().
        ON_FAILURE_RETURN(
                logger_set_min_level(
                        logger_level_from_string(mmb_args.log)));
    }

#if !defined(__ANDROID__)
    if (logger_min_level != kLoggerLevelNone) {
        // In MMBasic's own directory, beside the options and the history.
        char filename[PATH_MAX] = { '\0' };
        ON_FAILURE_RETURN(file_get_config_dir(filename, sizeof(filename)));
        MmResult result = path_mkdir(filename);
        if (FAILED(result) && result != kFileExists) return result;
        ON_FAILURE_RETURN(file_append_path(filename, "mmb4l.log", sizeof(filename)));
        ON_FAILURE_RETURN(logger_init(filename));
    }
#endif

    char banner[1024];
    ON_FAILURE_RETURN(get_name_and_version(banner, sizeof(banner)));
    LOG_INFO("starting %s", banner);

    return kOk;
}

static MmResult getenv_memory_heap_size(size_t *heap_size) {
    const char *value = getenv("MMB4L_HEAP_SIZE");
    if (value == NULL) {
        *heap_size = 0;
        return kOk;
    }

    errno = 0;
    char *endptr;
    unsigned long long heap_size_kb = strtoull(value, &endptr, 10);
    if (errno == ERANGE || value == endptr || *endptr != '\0' || heap_size_kb == 0 ||
        heap_size_kb > MEMORY_MAX_HEAP_SIZE / 1024) {
        return mmresult_ex(kInvalidArgument,
                           "invalid MMB4L_HEAP_SIZE '%s' (expected 1-%d KB)",
                           value, MEMORY_MAX_HEAP_SIZE / 1024);
    }

    *heap_size = (size_t) (heap_size_kb * 1024);
    return kOk;
}

int main(int argc, char *argv[]) {
// #ifdef _WIN32
//     // Attach debugger then set pause=false in the debugger to continue
//     volatile bool pause = true;
//     while (pause) mmtime_sleep_ns(SECONDS_TO_NANOSECONDS(100));
// #endif

    // TODO: It would be preferable to delay initialising the MMBasic heap until
    //       after command line parsing, option parsing and log initialisation.
    //       That way we configure the heap size from a command line option
    //       and/or MMBasic options and also log from memory_init(). To make
    //       this possible we would need to eliminate all use of the MMBasic
    //       heap from those areas.
    size_t heap_size = 0;  // 0 means use the default size.
    ON_FAILURE_EXIT(getenv_memory_heap_size(&heap_size));
    ON_FAILURE_EXIT(memory_init(heap_size));

#if defined(__ANDROID__)
    android_init();
#endif

    // Parse command line arguments
    MmResult result = cmdline_parse(argc, (const char **) argv, &mmb_args);
    if (FAILED(result)) {
        cmdline_print_error(&mmb_args, result);
        exit(EX_FAIL);
    }

    ON_FAILURE_EXIT(init_log());
    memory_log();

    // Show usage instructions and exit, if requested
    if (mmb_args.help) {
        exit(cmdline_print_help(mmb_args.help_topic) ? EX_OK : EX_FAIL);
    }
    if (mmb_args.status) {
        ON_FAILURE_EXIT(cmdline_print_status(&mmb_args));
        exit(EX_OK);
    }

#if defined(__ANDROID__)
    ON_FAILURE_EXIT(keybuf_init());
#else
    // Initialise the tty console.
    ON_FAILURE_EXIT(console_init(!mmb_args.show_prompt));
    atexit(handle_exit);
    ON_FAILURE_EXIT(keybuf_init());
    ON_FAILURE_EXIT(console_sync());
#endif

    if (mmb_args.version) {
        char banner[1024];
        ON_FAILURE_EXIT(get_banner(banner, sizeof(banner)));
        console_puts(banner);
        console_puts("\r\n");
        exit(EX_OK);
    }

    init_mmbasic_config_dir();
    init_options();

#if defined(__ANDROID__)
    mmb_state.default_simulate = kSimulatePicocalc;
#else
    mmb_state.default_simulate =
        (mmb_args.simulate == kSimulateUnspecified) ? SIMULATE_HOST : mmb_args.simulate;
    mmb_state.host_by_program = mmb_args.simulate == kSimulateUnspecified;
#endif

    ON_FAILURE_EXIT(InitBasic());
    vartbl_on_free = array_on_free;
    ON_FAILURE_EXIT(keyboard_init());

    //printf("Commands\n--------\n");
    //dump_token_table(commandtbl);
    //printf("\n");
    //printf("Tokens\n--------\n");
    //dump_token_table(tokentbl);

#if 0
    signal(SIGBREAK, IntHandler);  // CTRL-C handler
    signal(SIGINT, IntHandler);
#endif

    run_flag = mmb_args.run_cmd[0] != '\0';

    static bool autorun;  // kept over a longjmp()
    autorun = !run_flag && prepare_autorun();
    if (autorun) run_flag = true;

    if (mmb_args.show_prompt) {
        ON_FAILURE_EXIT(init_prompt());
    }
    set_start_directory();
    if (FAILED(file_getcwd(start_directory, sizeof(start_directory)))) *start_directory = '\0';

    // Note that weird restrictions on what you can do with the return value
    // from setjmp() mean we cannot simply write longjmp_handler(setjmp(mark));
    switch (setjmp(mark)) {
        case 0: break;
        case JMP_BREAK: longjmp_handler(JMP_BREAK); break;
        case JMP_END:   longjmp_handler(JMP_END); break;
        case JMP_ERROR: longjmp_handler(JMP_ERROR); break;
        case JMP_NEW:   longjmp_handler(JMP_NEW); break;
        case JMP_QUIT:  longjmp_handler(JMP_QUIT); break;
        case JMP_RESTART: longjmp_handler(JMP_RESTART); break;
        default:        longjmp_handler(JMP_UNEXPECTED); break;
    }

// #if defined(__ANDROID__)
//     return android_main(argc, argv);
// #endif

    while (!mmb_state.exiting) {
        if (restart_flag) run_flag = autorun = true;
        restart_flag = false;
        SDL_AtomicSet(&MMAbort, false);
        LocalIndex = 0;     // this should not be needed but it ensures that all
                            // space will be cleared
        calls_are_over(true);
        pointer_program_end();
        in_page = 0;
        page_expression = NULL;
        streamio_print_fnbr = 0;  // a break or an END inside PRINT #n leaves it set
        ClearTempMemory();  // clear temp string space (might have been used by
                            // the prompt)
        CurrentLinePtr = NULL;  // do not use the line number in error reporting
        int cursor_x = -1, cursor_y = -1;
        ON_FAILURE_EXIT(display_get_cursor_pos(false, &cursor_x, &cursor_y));
        if (cursor_x > 0) {
            display_puts("\r\n");  // prompt should be on a new line
        }
        //PrepareProgram(false); // This seems superflous so comment it out and see what breaks!
        // As on the CMM2: a SUB MM.PROMPT in the program prints the prompt
        // instead; if it fails, the next prompt is the plain one.
        static bool error_in_prompt = false;
        if (!run_flag) screen_keyboard_prompt();
        if (run_flag && autorun) {
            // No prompt ahead of AUTORUN.BAS, as on a board at power-up.
        } else if (mmb_args.show_prompt && !error_in_prompt && FindSubFun("MM.PROMPT", kSub) >= 0) {
            error_in_prompt = true;
            // fixed in PicoMite fabae0a
            // MM.PROMPT runs above the level of a SUB stopped by a break, so
            // its call does not clear that SUB's locals and CONTINUE can still
            // go back into it.
            LocalIndex = ContinuePoint ? ContinueLocalIndex : 0;
            calls_are_over(true);
            ExecuteProgram("MM.PROMPT\0");
            LocalIndex = 0;
            calls_are_over(true);
            display_flush();
        } else if (mmb_args.show_prompt) {
            display_puts("> ");  // print the prompt
            display_flush();
        }
        error_in_prompt = false;

        // This will clear all the interrupts including ON KEY
        // TODO: is this too drastic ? it means all interrupts will have been
        //       lost if the user tries to CONTINUE a program that has halted
        //       from CTRL-C or ERROR.
        interrupt_clear();

        memset(inpbuf, 0, INPBUF_SIZE);
        bool end_command = false;
        if (*mmb_end_command) {
            // END cmd$: the command the program left, run once at the prompt.
            if (mmb_args.show_prompt) {
                display_puts(mmb_end_command);
                display_puts("\r\n");
            }
            strcpy(inpbuf, mmb_end_command);
            *mmb_end_command = '\0';
            end_command = true;
        } else if (fm_take_return()) {
            strcpy(inpbuf, "FM");  // the program FM launched has ended
        } else if (run_flag) {
            if (mmb_args.show_prompt && !autorun) {
                display_puts(mmb_args.run_cmd);
                display_puts("\r\n");
            }
            strcpy(inpbuf, mmb_args.run_cmd);
            run_flag = false;
        } else {
            ON_FAILURE_ERROR_EX(prompt_get_input(), EXIT_FAILURE);
            ON_FAILURE_ERROR_EX(prompt_implied_calc(inpbuf), EXIT_FAILURE);
            ON_FAILURE_ERROR_EX(parse_transform_input_buffer(inpbuf), EXIT_FAILURE);
        }

        if (!*inpbuf) continue;  // ignore an empty line
        tokenise(end_command ? true : TOKENISE_PROMPT);  // turn into executable code
        if (*tknbuf == T_LINENBR)  // don't let someone use line numbers at the prompt
            tknbuf[0] = tknbuf[1] = tknbuf[2] = ' '; // convert the line number into spaces
        CurrentLinePtr = NULL;  // do not use the line number in error reporting

        ExecuteProgram(tknbuf);  // execute the line straight away
        if (end_command) mmb_state.exiting = !mmb_args.show_prompt && !fm_return_pending();
    }

    ON_FAILURE_LOG(streamio_close_all());
    // Only a prompt has loaded it: a run of a program alone would empty the file.
    if (mmb_args.show_prompt) ON_FAILURE_LOG(prompt_save_history(""));

    console_term(); // Restore original terminal settings before exiting.

#if defined(__ANDROID__)
    android_term();
    // 24-Jan-2026: The call to SDL_Quit() was segfaulting when built and run
    //              with Userland/Ubuntu but I have found previously it was
    //              necessary for the Android NDK build.
    LOG_INFO("SDL quit ...");
    SDL_Quit();  // Properly cleanup SDL
#endif

    LOG_INFO("exiting with code: %d", mmb_state.exit_code);
    return mmb_state.exit_code;
}

void IntHandler(int signo) {
#if 0
    signal(SIGBREAK, IntHandler);
    signal(SIGINT, IntHandler);
#endif
    SDL_AtomicSet(&MMAbort, true);
}

/**
 * Dump a memory area to the console in hexadecimal and ASCII format.
 * Displays 16 bytes per line with address, hex values, and printable characters.
 * 
 * @param p Pointer to the start of the memory area to dump
 * @param nbr Number of bytes to dump
 */
void dump(char *p, int nbr) {
    char buf1[80], buf2[80], *b1, *b2, *pt;
    b1 = buf1;
    b2 = buf2;
    display_puts(
        "   addr    0  1  2  3  4  5  6  7  8  9  A  B  C  D  E  F    "
        "0123456789ABCDEF\r\n");
    b1 += sprintf(b1, "%8" PRIxPTR ": ", (uintptr_t) p);
    for (pt = p; (uintptr_t)pt % 16 != 0; pt--) {
        b1 += sprintf(b1, "   ");
        b2 += sprintf(b2, " ");
    }
    while (nbr > 0) {
        b1 += sprintf(b1, "%02x ", *p);
        b2 += sprintf(b2, "%c", (*p >= ' ' && *p < 0x7f) ? *p : '.');
        p++;
        nbr--;
        if ((uintptr_t)p % 16 == 0) {
            display_puts(buf1);
            display_puts("   ");
            display_puts(buf2);
            b1 = buf1;
            b2 = buf2;
            b1 += sprintf(b1, "\r\n%8" PRIxPTR ": ", (uintptr_t) p);
        }
    }
    if (b2 != buf2) {
        display_puts(buf1);
        display_puts("   ");
        for (pt = p; (uintptr_t)pt % 16 != 0; pt++) {
            display_puts("   ");
        }
        display_puts(buf2);
    }
    display_puts("\r\n");
}

void dump_token_table(const struct s_tokentbl* tbl) {
    for (int i = 0;; i++) {
        printf("%3d:  %-15s, %5d, %5d, 0x%8" PRIxPTR "\n", i, tbl[i].name, tbl[i].type, tbl[i].precedence, (uintptr_t) tbl[i].fptr);
        if (*(tbl[i].name) == 0) break;
    }
}
