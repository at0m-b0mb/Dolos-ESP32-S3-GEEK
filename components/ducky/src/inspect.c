/*
 * inspect.c - the pre-arm Payload Inspector. See inspect.h for the why.
 *
 * Structurally this is the linter's twin: the same line walk, the same BOM
 * skip, the same block handling, the same "ask the interpreter what a line is"
 * control-flow oracle. Where the linter asks "is this line valid?", the
 * Inspector asks "what does this line DO?" and adds it up. Reusing the real
 * parser (ducky_parse_line) to count keystrokes means the preview can never
 * drift from what the player will actually type.
 */
#include "inspect.h"
#include "dscript.h"
#include "lint.h"
#include "unicode.h"
#include <string.h>
#include <ctype.h>
#include <stdlib.h>
#include <stdio.h>

#define INS_LINE_MAX 8192      /* must match the player's line buffer */
#define SATCAP(x) ((x) > 0xFFFFFFFFUL ? 0xFFFFFFFFu : (uint32_t)(x))

/* ---- small string helpers (same spirit as lint.c) ----------------------- */

static int ikw(const char *tok, const char *word)
{
    for (; *tok && *word; tok++, word++)
        if (toupper((unsigned char)*tok) != toupper((unsigned char)*word)) return 0;
    return *tok == 0 && *word == 0;
}

static int ikw_prefix(const char *s, const char *pfx, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (!s[i] || !pfx[i]) return 0;
        if (toupper((unsigned char)s[i]) != toupper((unsigned char)pfx[i])) return 0;
    }
    return 1;
}

static const char *ins_first_tok(const char *s, char *buf, size_t cap)
{
    size_t n = 0;
    while (*s == ' ' || *s == '\t') s++;
    while (*s && *s != ' ' && *s != '\t' && n < cap - 1) buf[n++] = *s++;
    buf[n] = 0;
    while (*s == ' ' || *s == '\t') s++;
    return s;
}

static void ins_first_word(const char *s, char *out, size_t cap)
{
    size_t n = 0;
    while (*s == ' ' || *s == '\t') s++;
    while (*s && *s != ' ' && *s != '\t' && n < cap - 1) out[n++] = *s++;
    out[n] = 0;
}

static bool ins_all_digits(const char *s)
{
    if (!*s) return false;
    for (; *s; s++) if (!isdigit((unsigned char)*s)) return false;
    return true;
}

/* A '$' that begins a variable reference ("$x", "$_OS"), as opposed to a
 * literal dollar sign in typed text ("$5.00"). */
static bool has_var_ref(const char *s)
{
    for (const char *p = s; *p; p++)
        if (*p == '$' && (isalpha((unsigned char)p[1]) || p[1] == '_'))
            return true;
    return false;
}

/* ---- danger flags -------------------------------------------------------- */

const char *danger_kind_name(danger_kind_t k)
{
    switch (k) {
        case FLAG_DOWNLOAD:    return "DOWNLOAD";
        case FLAG_URL:         return "URL";
        case FLAG_SHELL:       return "SHELL";
        case FLAG_ENCODED:     return "ENCODED";
        case FLAG_PERSIST:     return "PERSIST";
        case FLAG_DESTRUCTIVE: return "DESTRUCT";
        case FLAG_PRIVESC:     return "PRIVESC";
        case FLAG_STORAGE:     return "STORAGE";
        case FLAG_EXFIL:       return "EXFIL";
        default:               return "";
    }
}

/* Needle/kind/label table. Order matters: the first match on a line wins, so
 * the most telling signals come first (an encoded, hidden PowerShell line is
 * "ENCODED", not merely "SHELL"). All needles are lower-case; the haystack is
 * lower-cased before the search. */
static const struct { const char *needle; uint8_t kind; const char *label; } DANGER[] = {
    { "-encodedcommand",          FLAG_ENCODED,     "encoded command" },
    { "-enc ",                    FLAG_ENCODED,     "encoded command" },
    { "frombase64string",         FLAG_ENCODED,     "base64 decode" },
    { "-w hidden",                FLAG_ENCODED,     "hidden window" },
    { "-windowstyle hidden",      FLAG_ENCODED,     "hidden window" },
    { "invoke-webrequest",        FLAG_DOWNLOAD,    "downloads a file" },
    { "iwr ",                     FLAG_DOWNLOAD,    "downloads a file" },
    { "curl ",                    FLAG_DOWNLOAD,    "downloads a file" },
    { "wget ",                    FLAG_DOWNLOAD,    "downloads a file" },
    { "certutil",                 FLAG_DOWNLOAD,    "downloads (certutil)" },
    { "bitsadmin",                FLAG_DOWNLOAD,    "downloads (bitsadmin)" },
    { "net.webclient",            FLAG_DOWNLOAD,    "downloads a file" },
    { "downloadstring",           FLAG_DOWNLOAD,    "downloads a file" },
    { "downloadfile",             FLAG_DOWNLOAD,    "downloads a file" },
    { "reg add",                  FLAG_PERSIST,     "writes the registry" },
    { "reg delete",               FLAG_PERSIST,     "writes the registry" },
    { "schtasks",                 FLAG_PERSIST,     "scheduled task" },
    { "currentversion\\run",      FLAG_PERSIST,     "Run key persistence" },
    { "crontab",                  FLAG_PERSIST,     "cron persistence" },
    { "launchctl",                FLAG_PERSIST,     "launch agent" },
    { "rm -rf",                   FLAG_DESTRUCTIVE, "deletes files" },
    { "del /",                    FLAG_DESTRUCTIVE, "deletes files" },
    { "format ",                  FLAG_DESTRUCTIVE, "formats a disk" },
    { "diskpart",                 FLAG_DESTRUCTIVE, "disk partitioning" },
    { "mkfs",                     FLAG_DESTRUCTIVE, "formats a disk" },
    { "shutdown",                 FLAG_DESTRUCTIVE, "shuts down/reboots" },
    { "sudo ",                    FLAG_PRIVESC,     "elevates (sudo)" },
    { "runas",                    FLAG_PRIVESC,     "elevates (runas)" },
    { "powershell",               FLAG_SHELL,       "runs PowerShell" },
    { "mshta",                    FLAG_SHELL,       "mshta exec" },
    { "rundll32",                 FLAG_SHELL,       "rundll32 exec" },
    { "regsvr32",                 FLAG_SHELL,       "regsvr32 exec" },
    { "cmd /c",                   FLAG_SHELL,       "runs cmd" },
    { "cmd.exe",                  FLAG_SHELL,       "runs cmd" },
    { "bash -c",                  FLAG_SHELL,       "runs bash" },
    { "http://",                  FLAG_URL,         "types a URL" },
    { "https://",                 FLAG_URL,         "types a URL" },
};

static void add_flag(payload_summary_t *o, int line, uint8_t kind, const char *label)
{
    /* One flag of a given kind per line is plenty; and never duplicate the same
     * (line,kind) pair, which a drained long STRING could otherwise produce. */
    for (int i = 0; i < o->nflags; i++)
        if (o->flag[i].line == line && o->flag[i].kind == kind) return;
    if (o->nflags >= INSPECT_MAX_FLAGS) return;
    o->flag[o->nflags].line = line;
    o->flag[o->nflags].kind = kind;
    snprintf(o->flag[o->nflags].label, sizeof(o->flag[o->nflags].label), "%s", label);
    o->nflags++;
}

/* Scan one span of typed text for the first danger signal and record it. */
static void scan_danger(const char *text, int line, payload_summary_t *o)
{
    if (!text || !*text) return;
    char low[256];
    size_t n = 0;
    for (const char *p = text; *p && n < sizeof(low) - 1; p++)
        low[n++] = (char)tolower((unsigned char)*p);
    low[n] = 0;
    for (size_t i = 0; i < sizeof(DANGER) / sizeof(DANGER[0]); i++) {
        if (strstr(low, DANGER[i].needle)) {
            add_flag(o, line, DANGER[i].kind, DANGER[i].label);
            return;                      /* first (most telling) match wins */
        }
    }
}

/* ---- metadata header ----------------------------------------------------- */

/* "REM @title ..." / "# @category ..." before the first command. */
static void parse_meta(const char *comment_body, payload_summary_t *o)
{
    const char *s = comment_body;
    while (*s == ' ' || *s == '\t') s++;
    if (*s != '@') {
        /* A plain remark is a fallback title, once. */
        if (!o->title[0] && *s) {
            snprintf(o->title, sizeof(o->title), "%s", s);
            o->has_meta = true;
        }
        return;
    }
    s++;                                   /* past '@' */
    char key[16]; size_t k = 0;
    while (*s && *s != ' ' && *s != '\t' && *s != ':' && k < sizeof(key) - 1)
        key[k++] = (char)tolower((unsigned char)*s++);
    key[k] = 0;
    while (*s == ' ' || *s == '\t' || *s == ':') s++;
    if (ikw(key, "title") || ikw(key, "name")) {
        snprintf(o->title, sizeof(o->title), "%s", s);
        o->has_meta = true;
    } else if (ikw(key, "category") || ikw(key, "cat")) {
        snprintf(o->category, sizeof(o->category), "%s", s);
        o->has_meta = true;
    }
}

/* ---- the control-flow oracle (mirrors lint.c) ---------------------------- */

/* Library/control keywords the interpreter consumes. A loop or a conditional
 * makes the static keystroke count a lower bound, so those bump unresolved; a
 * plain VAR/DEFINE/FUNCTION-definition types nothing and resolves cleanly. */
static bool is_loop_or_cond(const char *t)
{
    return ikw_prefix(t, "WHILE", 5) || ikw_prefix(t, "IF ", 3) ||
           ikw_prefix(t, "ELSE_IF", 7) || ikw_prefix(t, "ELSEIF", 6);
}

void payload_inspect(const char *text, kb_layout_t layout, target_os_t os,
                     dolos_speed_t speed, uint32_t default_delay_ms,
                     payload_summary_t *out)
{
    memset(out, 0, sizeof(*out));
    if (!text) text = "";

    /* The linter's verdict, so one screen can show both. */
    ducky_lint_t lp;
    int probs = ducky_lint(text, layout, os, &lp, 1);
    out->lint_problems = probs;
    out->lint_line = probs ? lp.line : 0;

    /* Parser state, kept across lines so DEFAULTDELAY/STRINGDELAY changes and
     * REPEAT targets behave exactly as the player sees them. 8.7 KB, so it
     * lives off the stack like everywhere else in this engine. */
    static ducky_state_t *stp;
    if (!stp) stp = (ducky_state_t *)ducky_hot_alloc(sizeof(*stp));
    if (!stp) return;
    ducky_state_init(stp);
    stp->layout = layout;
    stp->target_os = os;
    stp->default_delay_ms = default_delay_ms;

    static ducky_action_t *acts;      /* 64 actions = 1 KB, shared */
    if (!acts) acts = (ducky_action_t *)ducky_hot_alloc(sizeof(ducky_action_t) * 64);
    if (!acts) return;

    static char *line;
    if (!line) line = (char *)ducky_hot_alloc(INS_LINE_MAX);
    if (!line) return;

    const uint32_t key_ms = 2u * (uint32_t)speed_key_delay_ms(speed);
    unsigned long est = 0;            /* accumulate wide, saturate at the end */

    /* Previous typing line's contribution, for REPEAT (which replays it). */
    long prev_keys = 0, prev_mouse = 0, prev_media = 0;
    unsigned long prev_delay = 0, prev_time = 0;

    const char *p = text;
    if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF)
        p += 3;

    /* Pre-scan FUNCTION names so a call to one is recognised as script logic. */
    static char fname[24][32]; int nfn = 0;
    for (const char *q = p; *q && nfn < 24; ) {
        const char *e2 = q; while (*e2 && *e2 != '\n') e2++;
        const char *t = q; while (*t == ' ' || *t == '\t') t++;
        if (ikw_prefix(t, "FUNCTION", 8)) {
            t += 8; while (*t == ' ' || *t == '\t') t++;
            int kk = 0;
            while (t < e2 && (isalnum((unsigned char)*t) || *t == '_') && kk < 31) fname[nfn][kk++] = *t++;
            fname[nfn][kk] = 0;
            if (kk) nfn++;
        }
        q = (*e2 == '\n') ? e2 + 1 : e2;
    }

    dscript_t *probe = dscript_shared();
    bool have_probe = probe && dscript_init(probe, text);

    int lineno = 0;
    bool in_block = 0;          /* inside a STRING/STRINGLN ... END_ block */
    bool in_rem = false;        /* inside REM_BLOCK ... END_REM            */
    bool seen_cmd = false;      /* for "header comments only count before code" */

    while (*p) {
        size_t l = 0;
        while (*p && *p != '\n') {
            if (l < INS_LINE_MAX - 1) line[l++] = *p;
            p++;
        }
        while (l > 0 && line[l - 1] == '\r') l--;
        line[l] = 0;
        if (*p == '\n') p++;
        lineno++;
        if ((lineno & 31) == 0) ducky_yield();

        const char *b = line;
        while (*b == ' ' || *b == '\t') b++;

        /* Inside a block, every line is typed text: count it and scan it. */
        if (in_block) {
            if (ikw_prefix(b, "END_STRINGLN", 12) || ikw_prefix(b, "END_STRING", 10)) {
                in_block = 0;
            } else {
                out->keystrokes += (long)strlen(b) + 1;    /* text + its newline */
                est += (strlen(b) + 1) * key_ms;
                scan_danger(b, lineno, out);
            }
            continue;
        }

        /* A block opener: bare STRING/STRINGLN with nothing after it, or the
         * _BLOCK/_BASH/_POWERSHELL forms. */
        {
            static const char *OPEN[] = { "STRINGLN_POWERSHELL", "STRINGLN_BLOCK", "STRINGLN_BASH",
                                          "STRING_POWERSHELL", "STRING_BLOCK", "STRING_BASH", NULL };
            bool opened = false;
            for (int q = 0; OPEN[q]; q++) {
                size_t ln2 = strlen(OPEN[q]);
                if (ikw_prefix(b, OPEN[q], ln2)) {
                    const char *a = b + ln2;
                    while (*a == ' ' || *a == '\t' || *a == '\r') a++;
                    if (*a == 0) { opened = true; break; }
                }
            }
            if (!opened && (ikw_prefix(b, "STRINGLN", 8) || ikw_prefix(b, "STRING", 6))) {
                const char *a = b + (ikw_prefix(b, "STRINGLN", 8) ? 8 : 6);
                while (*a == ' ' || *a == '\t' || *a == '\r') a++;
                if (*a == 0) opened = true;
            }
            if (opened) { in_block = 1; seen_cmd = true; out->command_lines++; continue; }
        }

        char tok[40];
        const char *rest = ins_first_tok(line, tok, sizeof(tok));
        if (tok[0] == 0) continue;                           /* blank */

        /* Comments: REM / # / "REM:" punctuation. Header metadata lives here. */
        if (tok[0] == '#' || ikw(tok, "REM") ||
            ((tok[0] == 'R' || tok[0] == 'r') && (tok[1] == 'E' || tok[1] == 'e') &&
             (tok[2] == 'M' || tok[2] == 'm') && tok[3] && !isalnum((unsigned char)tok[3]) && tok[3] != '_')) {
            if (!seen_cmd && lineno <= 20) parse_meta(rest, out);
            continue;
        }
        if (ikw(tok, "REM_BLOCK")) { in_rem = true; continue; }
        if (ikw(tok, "END_REM"))   { in_rem = false; continue; }
        if (in_rem) continue;

        /* A call to a function this payload defines expands into script we did
         * not statically walk: unresolved. */
        {
            char base[32]; size_t bl = 0;
            for (const char *q2 = tok; *q2 && *q2 != '(' && bl < sizeof(base) - 1; q2++) base[bl++] = *q2;
            base[bl] = 0;
            bool is_call = false;
            for (int q3 = 0; q3 < nfn; q3++) if (strcmp(base, fname[q3]) == 0) { is_call = true; break; }
            if (is_call) { out->unresolved_lines++; continue; }
        }

        /* Control-flow / library constructs the interpreter consumes. */
        if ((have_probe && dscript_is_consumed(probe, line)) ||
            ikw(tok, "IF") || ikw(tok, "WHILE") || ikw_prefix(b, "ELSE_IF", 7) ||
            ikw(tok, "VAR") || ikw(tok, "DEFINE") || ikw(tok, "FUNCTION")) {
            if (is_loop_or_cond(b)) {
                out->unresolved_lines++;
                if (ikw_prefix(b, "WHILE", 5)) out->has_loops = true;
            }
            continue;                        /* types nothing itself */
        }

        /* --- timing commands: DELAY / DEFAULTDELAY / STRINGDELAY --- */
        if (ikw(tok, "DELAY") || ikw(tok, "DEFAULTDELAY") || ikw(tok, "DEFAULT_DELAY") ||
            ikw(tok, "STRINGDELAY") || ikw(tok, "STRING_DELAY")) {
            char w[40]; ins_first_word(rest, w, sizeof(w));
            if (w[0] && !ins_all_digits(w)) {
                out->unresolved_lines++;     /* DELAY #CONST - resolved at run time */
            }
            /* Let the parser apply DEFAULTDELAY to the state and surface an
             * explicit DELAY as an action we time below. */
            int n = ducky_parse_line(stp, line, acts, 64);
            unsigned long ltime = 0, ldelay = 0;
            for (int i = 0; i < n; i++) if (acts[i].kind == DUCKY_DELAY) {
                ldelay += acts[i].delay_ms; ltime += acts[i].delay_ms;
            }
            if (ldelay) {
                out->explicit_delay_ms = SATCAP((unsigned long)out->explicit_delay_ms + ldelay);
                est += ltime;
                /* a DELAY line is a played line: it carries the trailing default */
                est += stp->default_delay_ms;
                prev_keys = prev_mouse = prev_media = 0;
                prev_delay = ldelay; prev_time = ltime + stp->default_delay_ms;
            }
            continue;
        }

        /* --- REPEAT: replays the previous command N more times --- */
        if (ikw(tok, "REPEAT")) {
            char w[40]; ins_first_word(rest, w, sizeof(w));
            if (!ins_all_digits(w)) { out->unresolved_lines++; continue; }
            long reps = strtol(w, NULL, 10);
            if (reps < 0) reps = 0;
            out->keystrokes      += prev_keys  * reps;
            out->mouse_actions   += prev_mouse * reps;
            out->media_actions   += prev_media * reps;
            out->explicit_delay_ms = SATCAP((unsigned long)out->explicit_delay_ms + prev_delay * (unsigned long)reps);
            est += prev_time * (unsigned long)reps;
            out->command_lines += (int)reps;
            continue;
        }

        /* --- STRING danger + unresolved-variable detection --- */
        if (ikw(tok, "STRING") || ikw(tok, "STRINGLN")) {
            if (has_var_ref(rest)) out->unresolved_lines++;
            scan_danger(rest, lineno, out);
        }

        /* --- everything else: parse to actions and tally --- */
        long lk = 0, lm = 0, lmed = 0;
        unsigned long ldelay = 0, ltime = 0;
        bool had_special = false;

        int n = ducky_parse_line(stp, line, acts, 64);
        for (;;) {
            for (int i = 0; i < n; i++) {
                switch (acts[i].kind) {
                    case DUCKY_KEY:      lk++;  ltime += key_ms; break;
                    case DUCKY_DELAY:    ldelay += acts[i].delay_ms; ltime += acts[i].delay_ms; break;
                    case DUCKY_MOUSE:    lm++;  ltime += key_ms; break;
                    case DUCKY_CONSUMER: lmed++; ltime += key_ms; break;
                    case DUCKY_SPECIAL:
                        had_special = true;
                        if (acts[i].special == DSP_ATTACKMODE_STORAGE) {
                            out->uses_storage = true;
                            add_flag(out, lineno, FLAG_STORAGE, "shares the SD card");
                        } else if (acts[i].special == DSP_EXFIL) {
                            out->uses_exfil = true;
                            add_flag(out, lineno, FLAG_EXFIL, "writes to the loot file");
                        }
                        break;
                    default: break;      /* HOLD/RELEASE/WAIT: no keystroke count */
                }
            }
            if (!stp->pending) break;
            n = ducky_continue(stp, acts, 64);
            if (n <= 0) break;
        }

        out->keystrokes    += lk;
        out->mouse_actions += lm;
        out->media_actions += lmed;
        if (ldelay) out->explicit_delay_ms = SATCAP((unsigned long)out->explicit_delay_ms + ldelay);
        est += ltime;

        if (lk || lm || lmed || had_special || ldelay) {
            out->command_lines++;
            seen_cmd = true;
            est += stp->default_delay_ms;       /* trailing inter-command delay */
            prev_keys = lk; prev_mouse = lm; prev_media = lmed;
            prev_delay = ldelay; prev_time = ltime + stp->default_delay_ms;
        }
    }

    out->est_runtime_ms = SATCAP(est);
}
