#include "dolos_test.h"
#include "inspect.h"
#include <string.h>

static void inspect(const char *txt, payload_summary_t *s)
{
    payload_inspect(txt, LAYOUT_US, OS_WINDOWS, SPEED_BALANCED, 0, s);
}

/* does the summary carry a flag of this kind on this line? */
static bool has_flag(const payload_summary_t *s, int line, danger_kind_t k)
{
    for (int i = 0; i < s->nflags; i++)
        if (s->flag[i].line == line && s->flag[i].kind == (uint8_t)k) return true;
    return false;
}
static bool any_flag(const payload_summary_t *s, danger_kind_t k)
{
    for (int i = 0; i < s->nflags; i++)
        if (s->flag[i].kind == (uint8_t)k) return true;
    return false;
}

TEST_MAIN_BEGIN
    payload_summary_t s;

    SUITE("inspect: keystrokes and command lines are counted");
    {
        inspect("STRING abc\nENTER\n", &s);
        CHECK(s.keystrokes == 4, "abc + ENTER = 4 keystrokes, got %ld", s.keystrokes);
        CHECK(s.command_lines == 2, "two command lines, got %d", s.command_lines);
        CHECK(s.est_runtime_ms > 0, "runtime estimate is non-zero, got %u", s.est_runtime_ms);
        CHECK(s.unresolved_lines == 0, "nothing unresolved, got %d", s.unresolved_lines);
    }

    SUITE("inspect: comments and blanks type nothing");
    {
        inspect("REM just a note\n\n# another\nSTRING hi\n", &s);
        CHECK(s.keystrokes == 2, "only 'hi' is typed, got %ld", s.keystrokes);
        CHECK(s.command_lines == 1, "one command line, got %d", s.command_lines);
    }

    SUITE("inspect: DELAY is summed, not typed");
    {
        inspect("DELAY 500\nSTRING x\nDELAY 250\n", &s);
        CHECK(s.keystrokes == 1, "one keystroke, got %ld", s.keystrokes);
        CHECK(s.explicit_delay_ms == 750, "500+250 ms of delay, got %u", s.explicit_delay_ms);
    }

    SUITE("inspect: REPEAT replays the previous command");
    {
        /* "STRING ab" types 2; REPEAT 3 replays it 3 more times -> 2 + 2*3 = 8 */
        inspect("STRING ab\nREPEAT 3\n", &s);
        CHECK(s.keystrokes == 8, "STRING ab + REPEAT 3 = 8 keystrokes, got %ld", s.keystrokes);
        /* a non-literal count cannot be expanded: it is unresolved, not guessed */
        inspect("STRING ab\nREPEAT $n\n", &s);
        CHECK(s.keystrokes == 2, "unexpandable REPEAT leaves the base count, got %ld", s.keystrokes);
        CHECK(s.unresolved_lines >= 1, "REPEAT $n is unresolved, got %d", s.unresolved_lines);
    }

    SUITE("inspect: DEFAULTDELAY changes the inter-command delay");
    {
        payload_summary_t a, b;
        payload_inspect("STRING x\nSTRING y\n",                 LAYOUT_US, OS_WINDOWS, SPEED_BALANCED, 0, &a);
        payload_inspect("DEFAULTDELAY 100\nSTRING x\nSTRING y\n", LAYOUT_US, OS_WINDOWS, SPEED_BALANCED, 0, &b);
        CHECK(b.est_runtime_ms > a.est_runtime_ms, "a larger default delay lengthens the estimate (%u vs %u)",
              b.est_runtime_ms, a.est_runtime_ms);
    }

    SUITE("inspect: danger flags - encoded/download/shell");
    {
        inspect("STRING powershell -enc ZQBjAGgA\n", &s);
        CHECK(s.nflags >= 1 && has_flag(&s, 1, FLAG_ENCODED),
              "an -enc PowerShell line is flagged ENCODED (nflags=%d)", s.nflags);

        inspect("STRING curl http://host/x -o y\n", &s);
        CHECK(has_flag(&s, 1, FLAG_DOWNLOAD), "a curl line is flagged DOWNLOAD");

        inspect("STRING sudo rm -rf /tmp/x\n", &s);
        CHECK(any_flag(&s, FLAG_PRIVESC) || any_flag(&s, FLAG_DESTRUCTIVE),
              "sudo/rm is flagged (privesc or destructive)");
    }

    SUITE("inspect: a benign payload raises no flags");
    {
        inspect("REM safe\nGUI r\nSTRING notepad\nENTER\nSTRING hello world\n", &s);
        CHECK(s.nflags == 0, "nothing dangerous, got %d flag(s)", s.nflags);
    }

    SUITE("inspect: device specials - EXFIL and STORAGE");
    {
        inspect("EXFIL hello\n", &s);
        CHECK(s.uses_exfil, "EXFIL is recognised");
        CHECK(any_flag(&s, FLAG_EXFIL), "EXFIL is flagged");

        inspect("ATTACKMODE HID STORAGE\n", &s);
        CHECK(s.uses_storage, "ATTACKMODE STORAGE is recognised");
        CHECK(any_flag(&s, FLAG_STORAGE), "STORAGE is flagged");
    }

    SUITE("inspect: loops and variables are unresolved, not invented");
    {
        inspect("WHILE ($i < 5)\nSTRING a\nEND_WHILE\n", &s);
        CHECK(s.has_loops, "a WHILE loop is noticed");
        CHECK(s.unresolved_lines >= 1, "the loop is unresolved, got %d", s.unresolved_lines);

        inspect("STRING Hello $name here\n", &s);
        CHECK(s.unresolved_lines >= 1, "a $var in a STRING is unresolved, got %d", s.unresolved_lines);
        CHECK(s.keystrokes > 0, "but the visible characters are still a lower bound, got %ld", s.keystrokes);
    }

    SUITE("inspect: metadata header");
    {
        inspect("REM @title Grab the Wi-Fi keys\nREM @category recon\nSTRING x\n", &s);
        CHECK(s.has_meta, "declared metadata is noticed");
        CHECK(strcmp(s.title, "Grab the Wi-Fi keys") == 0, "title parsed: '%s'", s.title);
        CHECK(strcmp(s.category, "recon") == 0, "category parsed: '%s'", s.category);

        inspect("REM just a plain note\nSTRING x\n", &s);
        CHECK(strcmp(s.title, "just a plain note") == 0, "a plain REM is a fallback title: '%s'", s.title);
    }

    SUITE("inspect: the linter verdict is carried along");
    {
        inspect("FLY TO THE MOON\n", &s);
        CHECK(s.lint_problems >= 1, "a broken payload reports lint problems, got %d", s.lint_problems);
        CHECK(s.lint_line == 1, "on line 1, got %d", s.lint_line);

        inspect("STRING ok\nENTER\n", &s);
        CHECK(s.lint_problems == 0, "a clean payload has no lint problems, got %d", s.lint_problems);
    }

    SUITE("inspect: STRING blocks count their content as typed text");
    {
        inspect("STRINGLN_BLOCK\npowershell -w hidden\nEND_STRINGLN\nENTER\n", &s);
        CHECK(s.keystrokes > 0, "block content is counted, got %ld", s.keystrokes);
        CHECK(any_flag(&s, FLAG_ENCODED), "danger inside a block is flagged");
    }

    SUITE("inspect: robust against junk and empties");
    {
        payload_inspect("", LAYOUT_US, OS_WINDOWS, SPEED_FAST, 0, &s);
        CHECK(s.keystrokes == 0 && s.nflags == 0, "empty payload is empty");
        /* a pile of bytes must not crash or over-run (ASan would catch it) */
        char junk[1024];
        for (size_t i = 0; i < sizeof(junk) - 1; i++) junk[i] = (char)(33 + (i * 7) % 90);
        junk[sizeof(junk) - 1] = 0;
        payload_inspect(junk, LAYOUT_US, OS_WINDOWS, SPEED_RELIABLE, 40, &s);
        CHECK(1, "junk input did not crash");
    }
TEST_MAIN_END
