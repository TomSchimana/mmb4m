/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_frame.h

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

#include <string.h>

#include "editor_beautify.h"

#define STRUCTENABLED

static int beautify_token_match(const char *up, int idx, const char *kw)
{
    int klen = (int)strlen(kw);
    for (int i = 0; i < klen; i++)
    {
        if (up[idx + i] != kw[i])
            return 0;
    }
    char nxt = up[idx + klen];
    return (nxt == 0 || nxt == ' ' || nxt == '\t' || nxt == ':');
}

/* The depth of block comments after a line, counted as the editor's colouring
 * counts it. */
static int beautify_comment_depth(const unsigned char *p, const unsigned char *eol, int depth)
{
    int in_str = 0;
    for (; p < eol; p++)
    {
        if (*p == '"')
            in_str = !in_str;
        else if (in_str)
            continue;
        else if (*p == '\'' && depth == 0)
            break;
        else if (p[0] == '/' && p[1] == '*')
            depth++, p++;
        else if (p[0] == '*' && p[1] == '/' && depth > 0)
            depth--, p++;
    }
    return depth;
}

int editor_beautify_has_stray_blanks(const char *text)
{
    unsigned char *p = (unsigned char *) text;
    int prev_was_end_sub_or_func = 0;
    while (*p)
    {
        unsigned char *line_start = p;
        unsigned char *eol = p;
        while (*eol && *eol != '\n')
            eol++;

        unsigned char *t = line_start;
        while (t < eol && (*t == ' ' || *t == '\t'))
            t++;
        int blank = (t >= eol);

        if (blank)
        {
            if (!prev_was_end_sub_or_func)
                return 1;
            prev_was_end_sub_or_func = 0; /* don't allow a 2nd freebie */
        }
        else
        {
            char up[16] = {0};
            int ulen = 0;
            for (unsigned char *q = t; q < eol && ulen < (int)sizeof(up) - 1; q++)
            {
                char ch = (char)*q;
                if (ch >= 'a' && ch <= 'z')
                    ch = (char)(ch - 32);
                up[ulen++] = ch;
            }
            prev_was_end_sub_or_func =
                (beautify_token_match(up, 0, "END") &&
                 (beautify_token_match(up, 4, "SUB") ||
                  beautify_token_match(up, 4, "FUNCTION")));
        }
        p = eol + (*eol == '\n' ? 1 : 0);
    }
    return 0;
}

/*
 * Indents a program by its blocks, two spaces a level, and puts a blank line
 * after each END SUB and END FUNCTION. From the PicoMite's editor (F12).
 *
 * text is changed in place, size is that of its buffer. Returns 0 when the
 * buffer is full, then the text is partly done.
 */
int editor_beautify(char *text, int size, int keep_blanks)
{
    unsigned char *const buf = (unsigned char *) text;
    int line_number_base = 0; /* if >0, programs uses line numbers and this
                               * is the column at which statements start
                               * (= longest line-number width + 1).        */
    /* ---- Pass 1: optionally remove blank/whitespace-only lines, and at the
     *               same time work out whether the program is line-numbered.
     *               It is considered numbered iff the first non-blank,
     *               non-comment line begins with a run of digits followed by
     *               whitespace, ':' or end-of-line.  When that is the case
     *               we record the width of the longest such leading number
     *               so that all subsequent lines can be aligned past it.
     *               When keep_blanks is non-zero we leave blank lines in
     *               place (they are still emitted to the output buffer) but
     *               otherwise behave identically.                          */
    {
        unsigned char *src = buf;
        unsigned char *dst = buf;
        int saw_first = 0;
        int numbered_program = 0;
        int max_num_len = 0;
        int prev_emitted_blank = 0;
        while (*src)
        {
            unsigned char *line_start = src;
            unsigned char *eol = src;
            while (*eol && *eol != '\n')
                eol++;
            unsigned char *t = line_start;
            while (t < eol && (*t == ' ' || *t == '\t'))
                t++;
            int blank = (t >= eol);
            int line_len = (int)(eol - line_start) + (*eol == '\n' ? 1 : 0);
            if (blank)
            {
                if (keep_blanks && !prev_emitted_blank)
                {
                    /* Emit a single normalised blank line ('\n').  Because
                     * dst <= line_start (we only ever shrink), writing one
                     * byte is always safe. */
                    *dst++ = '\n';
                    prev_emitted_blank = 1;
                }
                /* otherwise: drop the blank line entirely */
            }
            else
            {
                /* Is this line a comment-only line? */
                int is_cmt = 0;
                if (*t == '\'')
                    is_cmt = 1;
                else if ((eol - t) >= 3 &&
                         (t[0] == 'R' || t[0] == 'r') &&
                         (t[1] == 'E' || t[1] == 'e') &&
                         (t[2] == 'M' || t[2] == 'm') &&
                         ((eol - t) == 3 || t[3] == ' ' || t[3] == '\t'))
                    is_cmt = 1;

                /* Measure leading line-number, if any. */
                int num_len = 0;
                {
                    const unsigned char *r = t;
                    while (r < eol && *r >= '0' && *r <= '9')
                        r++;
                    if (r > t && (r >= eol || *r == ' ' || *r == '\t' ||
                                  *r == ':'))
                        num_len = (int)(r - t);
                }
                if (!saw_first && !is_cmt)
                {
                    saw_first = 1;
                    if (num_len > 0)
                        numbered_program = 1;
                }
                if (numbered_program && num_len > max_num_len)
                    max_num_len = num_len;

                if (dst != line_start)
                    memmove(dst, line_start, line_len);
                dst += line_len;
                prev_emitted_blank = 0;
            }
            src = line_start + line_len;
        }
        *dst = 0;
        if (numbered_program)
            line_number_base = max_num_len + 1;
    }

    /* ---- Pass 2: insert one blank line after each END SUB / END FUNCTION
     *               (except at end of buffer).  Inserting after the end of
     *               a routine - rather than before its SUB/FUNCTION header -
     *               keeps any leading comment block attached to the routine
     *               that it documents.                                     */
    {
        unsigned char *p = buf;
        while (*p)
        {
            unsigned char *line_start = p;
            unsigned char *eol = p;
            while (*eol && *eol != '\n')
                eol++;

            unsigned char *s = line_start;
            while (s < eol && (*s == ' ' || *s == '\t'))
                s++;

            char up[16] = {0};
            int ulen = 0;
            for (unsigned char *q = s; q < eol && ulen < (int)sizeof(up) - 1; q++)
            {
                char ch = (char)*q;
                if (ch >= 'a' && ch <= 'z')
                    ch = (char)(ch - 32);
                up[ulen++] = ch;
            }

            int is_end_sub_or_func = (beautify_token_match(up, 0, "END") &&
                                      (beautify_token_match(up, 4, "SUB") ||
                                       beautify_token_match(up, 4, "FUNCTION")));

            /* Move to start of the next line. */
            unsigned char *next_line = eol + (*eol == '\n' ? 1 : 0);

            if (is_end_sub_or_func && *next_line)
            {
                /* If the next line is already blank, no need to insert one. */
                int next_is_blank = 0;
                {
                    unsigned char *u = next_line;
                    while (*u == ' ' || *u == '\t')
                        u++;
                    if (*u == '\n' || *u == 0)
                        next_is_blank = 1;
                }
                if (!next_is_blank)
                {
                    /* Insert a single '\n' at next_line.  Need 1 byte of room. */
                    unsigned char *bufend = next_line;
                    while (*bufend)
                        bufend++;
                    if ((bufend - buf) + 1 >= size - 10)
                    {
                        return 0;
                    }
                    int tail_len = (int)(bufend - next_line) + 1; /* incl. NUL */
                    memmove(next_line + 1, next_line, tail_len);
                    *next_line = '\n';
                    next_line++;
                }
            }

            p = next_line;
        }
    }

    /* ---- Pass 3: re-indent each line based on block structure ---- */
    int level = 0;
    int block_comment = 0; /* the depth of block comments */
    unsigned char *p = buf;

    while (*p)
    {
        unsigned char *line_start = p;

        /* Find current end-of-line and the existing leading whitespace */
        unsigned char *eol = p;
        while (*eol && *eol != '\n')
            eol++;

        /* A line that begins inside a block comment is left as it is */
        const int inside = block_comment > 0;
        block_comment = beautify_comment_depth(line_start, eol, block_comment);
        if (inside)
        {
            p = (*eol == '\n') ? eol + 1 : eol;
            continue;
        }

        unsigned char *s = line_start;
        while (s < eol && (*s == ' ' || *s == '\t'))
            s++;

        /* Build a small uppercase token buffer for keyword sniffing */
        char up[40] = {0};
        int ulen = 0;
        for (unsigned char *q = s; q < eol && ulen < (int)sizeof(up) - 1; q++)
        {
            char ch = (char)*q;
            if (ch >= 'a' && ch <= 'z')
                ch = (char)(ch - 32);
            up[ulen++] = ch;
        }

        int dedent_self = 0;
        int indent_after = 0;
        int is_blank = (s >= eol);
        int is_comment = 0;
        int is_label = 0;
        int is_line_number = 0;
        int line_number_len = 0;
        if (!is_blank)
        {
            if (*s == '\'' || (s[0] == '/' && s[1] == '*'))
                is_comment = 1;
            else if (ulen >= 3 && up[0] == 'R' && up[1] == 'E' && up[2] == 'M' &&
                     (ulen == 3 || up[3] == ' ' || up[3] == '\t'))
                is_comment = 1;
            else if (*s >= '0' && *s <= '9')
            {
                /* Detect a leading line number: a run of digits followed by
                 * whitespace, end-of-line or ':'.  Treated like a label so
                 * that classic line-numbered BASIC is not pushed off to the
                 * right by surrounding block structure. */
                const unsigned char *r = s;
                while (r < eol && *r >= '0' && *r <= '9')
                    r++;
                if (r > s && (r >= eol || *r == ' ' || *r == '\t' || *r == ':'))
                {
                    is_line_number = 1;
                    line_number_len = (int)(r - s);
                }
            }
            else
            {
                /* Detect a leading label: identifier ([A-Za-z_][A-Za-z0-9_]*)
                 * immediately followed by ':'.  Such lines are kept flush
                 * left so that targets of GOTO/GOSUB stay visible even when
                 * they appear inside an indented block. */
                unsigned char c0 = *s;
                if ((c0 >= 'A' && c0 <= 'Z') || (c0 >= 'a' && c0 <= 'z') ||
                    c0 == '_')
                {
                    const unsigned char *r = s + 1;
                    while (r < eol)
                    {
                        unsigned char ch = *r;
                        if ((ch >= 'A' && ch <= 'Z') ||
                            (ch >= 'a' && ch <= 'z') ||
                            (ch >= '0' && ch <= '9') || ch == '_')
                            r++;
                        else
                            break;
                    }
                    if (r < eol && *r == ':')
                        is_label = 1;
                }
            }
        }

        if (!is_blank && !is_comment)
        {
            /* Walk the line statement-by-statement, splitting at ':' outside
             * string literals and stopping at the start of any trailing
             * comment.  For each statement classify whether it opens
             * (FOR, DO, SUB, FUNCTION, TYPE, SELECT CASE, multi-line IF),
             * closes (NEXT, LOOP, END IF / ENDIF, END SELECT / SUB / FUNCTION /
             * TYPE) or is a middle clause (ELSE, ELSEIF, CASE).  Accumulate
             * the net indent change for the line so that single-line forms
             * such as  FOR i=1 TO 9:a(i)=i:NEXT  cancel out and do not
             * indent following lines.                                       */
            const unsigned char *q = s;
            /* Skip a leading line number so that the keyword classifier
             * sees the actual statement (e.g. DO/LOOP/SUB/END SUB) that
             * follows the digits. */
            if (is_line_number)
                q = s + line_number_len;
            int first_stmt = 1;
            int in_str = 0;
            while (q < eol)
            {
                while (q < eol && (*q == ' ' || *q == '\t'))
                    q++;
                const unsigned char *stmt_start = q;
                const unsigned char *stmt_end = NULL;

                while (q < eol)
                {
                    char ch = (char)*q;
                    if (ch == '"')
                        in_str = !in_str;
                    else if (ch == '\'' && !in_str)
                    {
                        stmt_end = q;
                        q = eol; /* trailing comment ends scanning */
                        break;
                    }
                    else if (ch == ':' && !in_str)
                        break;
                    q++;
                }
                if (stmt_end == NULL)
                    stmt_end = q;
                if (q < eol && *q == ':')
                    q++;

                if (stmt_end <= stmt_start)
                {
                    first_stmt = 0;
                    continue;
                }

                char kw[16] = {0};
                int klen = 0;
                for (const unsigned char *r = stmt_start;
                     r < stmt_end && klen < (int)sizeof(kw) - 1; r++)
                {
                    char ch = (char)*r;
                    if (ch >= 'a' && ch <= 'z')
                        ch = (char)(ch - 32);
                    kw[klen++] = ch;
                }

                int open_kw = 0, close_kw = 0, middle_kw = 0;

                if (beautify_token_match(kw, 0, "ENDIF") ||
                    beautify_token_match(kw, 0, "NEXT") ||
                    beautify_token_match(kw, 0, "LOOP") ||
                    (beautify_token_match(kw, 0, "END") &&
                     (beautify_token_match(kw, 4, "IF") ||
                      beautify_token_match(kw, 4, "SELECT") ||
                      beautify_token_match(kw, 4, "FUNCTION") ||
                      beautify_token_match(kw, 4, "SUB")
#ifdef STRUCTENABLED
                      || beautify_token_match(kw, 4, "TYPE")
#endif
                          )))
                    close_kw = 1;
                else if (beautify_token_match(kw, 0, "ELSE") ||
                         beautify_token_match(kw, 0, "ELSEIF") ||
                         beautify_token_match(kw, 0, "CASE"))
                    middle_kw = 1;

                if (beautify_token_match(kw, 0, "FOR") ||
                    beautify_token_match(kw, 0, "DO") ||
                    beautify_token_match(kw, 0, "FUNCTION") ||
                    beautify_token_match(kw, 0, "SUB")
#ifdef STRUCTENABLED
                    || beautify_token_match(kw, 0, "TYPE")
#endif
                    || (beautify_token_match(kw, 0, "SELECT") &&
                        beautify_token_match(kw, 7, "CASE")))
                    open_kw = 1;
                else if (beautify_token_match(kw, 0, "IF"))
                {
                    int found_after = -1;
                    for (const unsigned char *r = stmt_start + 2;
                         r + 4 < stmt_end; r++)
                    {
                        if ((r[0] == ' ' || r[0] == '\t') &&
                            (r[1] == 'T' || r[1] == 't') &&
                            (r[2] == 'H' || r[2] == 'h') &&
                            (r[3] == 'E' || r[3] == 'e') &&
                            (r[4] == 'N' || r[4] == 'n'))
                        {
                            const unsigned char *after = r + 5;
                            if (after == stmt_end || *after == ' ' || *after == '\t')
                            {
                                found_after = (int)(after - stmt_start);
                                break;
                            }
                        }
                    }
                    if (found_after >= 0)
                    {
                        const unsigned char *a = stmt_start + found_after;
                        while (a < stmt_end && (*a == ' ' || *a == '\t'))
                            a++;
                        if (a >= stmt_end)
                            open_kw = 1;
                    }
                }

                if (first_stmt)
                {
                    if (close_kw)
                        dedent_self = 1;
                    else if (middle_kw)
                    {
                        dedent_self = 1;
                        indent_after += 1;
                    }
                    if (open_kw)
                        indent_after += 1;
                }
                else
                {
                    if (close_kw)
                        indent_after -= 1;
                    else if (open_kw)
                        indent_after += 1;
                    /* middle clauses inside a colon-joined line are
                     * structurally unusual; treat as no-op.                */
                }

                first_stmt = 0;
            }
        }

        int line_indent = level - dedent_self;
        if (line_indent < 0)
            line_indent = 0;
        int want_spaces;
        if (is_blank)
            want_spaces = 0;
        else if (is_label)
            want_spaces = 0; /* labels stay flush left */
        else if (is_line_number)
            want_spaces = 0; /* digits go to col 0; gap fixed up below */
        else
            want_spaces = line_number_base + line_indent * 2;
        int have_spaces = (int)(s - line_start);

        /* Adjust leading whitespace in place by shifting the tail of the buffer */
        if (want_spaces != have_spaces)
        {
            int diff = want_spaces - have_spaces; /* >0 grow, <0 shrink */

            /* Find end of buffer (NUL terminator) */
            unsigned char *bufend = s;
            while (*bufend)
                bufend++;
            int tail_len = (int)(bufend - s); /* bytes from s through, not incl. NUL */

            if (diff > 0)
            {
                /* Need to grow: ensure there's room (10-byte slack like editInsertChar) */
                if ((bufend - buf) + diff >= size - 10)
                {
                    return 0;
                }
                /* Shift tail (including NUL) right by diff */
                memmove(s + diff, s, tail_len + 1);
            }
            else
            {
                /* Shrink: shift tail (including NUL) left by -diff */
                memmove(s + diff, s, tail_len + 1);
            }

            /* Fill new leading spaces */
            for (int i = 0; i < want_spaces; i++)
                line_start[i] = ' ';

            /* Recompute eol after shift */
            eol = line_start + want_spaces;
            while (*eol && *eol != '\n')
                eol++;
        }
        else
        {
            /* Same width - just rewrite spaces (in case some were tabs) */
            for (int i = 0; i < want_spaces; i++)
                line_start[i] = ' ';
        }

        /* For numbered lines, normalise the gap between the line number and
         * the following statement so the statement aligns at
         * line_number_base + line_indent*2 (with a minimum of one space). */
        if (is_line_number)
        {
            unsigned char *num_end = line_start + line_number_len;
            unsigned char *gap_end = num_end;
            while (*gap_end == ' ' || *gap_end == '\t')
                gap_end++;
            if (*gap_end != 0 && *gap_end != '\n')
            {
                int have_gap = (int)(gap_end - num_end);
                int target_col = line_number_base + line_indent * 2;
                int want_gap = target_col - line_number_len;
                if (want_gap < 1)
                    want_gap = 1;
                int diff = want_gap - have_gap;
                if (diff != 0)
                {
                    unsigned char *bufend = gap_end;
                    while (*bufend)
                        bufend++;
                    int tail_len = (int)(bufend - gap_end);
                    if (diff > 0 &&
                        (bufend - buf) + diff >= size - 10)
                    {
                        return 0;
                    }
                    memmove(gap_end + diff, gap_end, tail_len + 1);
                }
                for (int i = 0; i < want_gap; i++)
                    num_end[i] = ' ';
                eol = num_end + want_gap;
                while (*eol && *eol != '\n')
                    eol++;
            }
        }

        /* Advance to the character after the newline (or end) */
        p = eol;
        if (*p == '\n')
            p++;

        if (dedent_self)
            level--;
        if (indent_after)
            level++;
        if (level < 0)
            level = 0;
    }
    return 1;
}
