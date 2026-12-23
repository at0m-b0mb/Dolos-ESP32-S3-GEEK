/*
 * inspect.h - a pre-arm briefing for a DuckyScript payload ("Rehearsal").
 *
 * The linter answers one question: will this payload fire at all? The Inspector
 * answers the next one: if I arm it, WHAT is it about to do to the host? It is
 * the on-screen expression of the whole device - you always see what it is
 * doing - moved one step earlier, to before the first BOOT hold.
 *
 * It is a STATIC analyser: it reads the text and reports, it never executes the
 * interpreter. That is deliberate. Running the script to measure it would mean
 * running a payload's loops (up to a million steps) and would need a live host
 * to answer $_OS and the lock LEDs - the opposite of a safe preview. So the
 * numbers here are honest estimates, and anything the analyser cannot resolve
 * without running - a $variable inside a STRING, a WHILE body, a REPEAT whose
 * count is a constant - is COUNTED and reported as unresolved rather than
 * guessed at. When unresolved_lines > 0 the keystroke and time figures are a
 * lower bound, and the UI says so.
 *
 * Like the rest of the engine: pure C, no hardware, fully host-tested. It uses
 * the real parser (ducky_parse_line) and the real control-flow oracle
 * (dscript_is_consumed) as its source of truth, exactly as the linter does, so
 * the two can never disagree about what a line is.
 */
#ifndef DOLOS_INSPECT_H
#define DOLOS_INSPECT_H

#include <stdbool.h>
#include <stdint.h>
#include "ducky.h"      /* target_os_t                     */
#include "layout.h"     /* kb_layout_t                     */
#include "dconfig.h"    /* dolos_speed_t, speed_key_delay  */

#ifdef __cplusplus
extern "C" {
#endif

/* The kind of thing a flagged line does, in plain operator language. The UI
 * prints a one-word tag plus the line number; nothing is ever BLOCKED on a
 * flag - a dangerous-but-valid payload is the operator's call, and the linter
 * already refuses the ones that are actually broken. */
typedef enum {
    FLAG_NONE = 0,
    FLAG_DOWNLOAD,     /* pulls a file from the network (curl/iwr/certutil...) */
    FLAG_URL,          /* types a URL                                          */
    FLAG_SHELL,        /* spawns an interpreter (powershell/mshta/rundll32...) */
    FLAG_ENCODED,      /* an encoded / hidden command line (-enc, -w hidden)   */
    FLAG_PERSIST,      /* installs persistence (Run key, schtasks, cron...)    */
    FLAG_DESTRUCTIVE,  /* deletes/formats/shuts down                           */
    FLAG_PRIVESC,      /* elevates (sudo / runas)                              */
    FLAG_STORAGE,      /* ATTACKMODE STORAGE - hands the card to the host      */
    FLAG_EXFIL,        /* EXFIL - writes to the loot file                      */
} danger_kind_t;

typedef struct {
    int     line;        /* 1-based line number                 */
    uint8_t kind;        /* danger_kind_t                       */
    char    label[28];   /* short, screen-sized description     */
} payload_flag_t;

#define INSPECT_MAX_FLAGS 16
#define INSPECT_TITLE_MAX 48
#define INSPECT_CAT_MAX   24

typedef struct {
    /* Metadata, if the payload declares any in a header comment:
     *   REM @title   Grab the Wi-Fi keys
     *   REM @category recon
     * Falls back to the first plain REM line as a title. has_meta is false when
     * the payload said nothing about itself. */
    char title[INSPECT_TITLE_MAX];
    char category[INSPECT_CAT_MAX];
    bool has_meta;

    /* What it will do, statically. */
    long     keystrokes;        /* key taps (STRING chars + named keys + chords) */
    long     mouse_actions;
    long     media_actions;
    uint32_t explicit_delay_ms; /* the sum of DELAY commands only               */
    uint32_t est_runtime_ms;    /* keystrokes + delays; a LOWER BOUND if unresolved>0 */

    int  command_lines;         /* lines that actually do something             */
    bool uses_storage;          /* an ATTACKMODE STORAGE appears                */
    bool uses_exfil;            /* an EXFIL appears                             */

    /* What it could not resolve without running. */
    int  unresolved_lines;      /* $var in a STRING, WHILE/IF/FUNCTION bodies,
                                   REPEAT/DELAY with a non-literal count         */
    bool has_loops;             /* a WHILE or a FOR-style construct is present   */

    int           nflags;
    payload_flag_t flag[INSPECT_MAX_FLAGS];

    /* The linter's verdict, carried along so one screen can say both "here is
     * what it does" and "...but it will not arm: line N". 0 = clean. */
    int lint_problems;
    int lint_line;              /* 1-based line of the first lint problem, 0 none */
} payload_summary_t;

/* Inspect `text`. `layout`/`os`/`speed` are the device's CURRENT settings, so
 * the keystroke/time estimate matches how this device would actually type it.
 * `default_delay_ms` is the configured inter-command delay (DOLOS.CFG), used as
 * the starting value before any DEFAULTDELAY line changes it. Everything is
 * written into *out (which is fully overwritten). Safe on any input. */
void payload_inspect(const char *text, kb_layout_t layout, target_os_t os,
                     dolos_speed_t speed, uint32_t default_delay_ms,
                     payload_summary_t *out);

/* The one-word tag the UI prints for a flag kind ("DOWNLOAD", "SHELL", ...). */
const char *danger_kind_name(danger_kind_t k);

#ifdef __cplusplus
}
#endif
#endif /* DOLOS_INSPECT_H */
