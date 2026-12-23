/*
 * loadout.c - DOLOS.LDO parser + apply. See loadout.h for the format and the
 * scope boundary (mission settings only; never the device's network posture).
 *
 * Modelled on dconfig.c's line handling so the two files behave the same way on
 * whitespace, comments and over-long lines. It never executes anything and has
 * no hardware dependency.
 */
#include "loadout.h"
#include "layout.h"    /* layout_from_name */
#include "unicode.h"   /* os_from_name    */
#include <string.h>
#include <stdlib.h>
#include <stdio.h>     /* snprintf        */
#include <ctype.h>

static bool ieq(const char *a, const char *b)
{
    if (!a || !b) return false;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
        a++; b++;
    }
    return *a == *b;
}

static void copy_trim(char *dst, size_t cap, const char *src)
{
    while (*src == ' ' || *src == '\t') src++;
    size_t n = strlen(src);
    while (n && (src[n-1]==' '||src[n-1]=='\t'||src[n-1]=='\r')) n--;
    if (n > cap - 1) n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = 0;
}

/* digits '1'..'9' only, mirroring the CFG arm_pin rule */
static void set_pin(char *dst, size_t cap, const char *val)
{
    size_t i = 0;
    for (const char *q = val; *q && i < cap - 1; q++)
        if (*q >= '1' && *q <= '9') dst[i++] = *q;
    dst[i] = 0;
}

static dolos_speed_t speed_of(const char *val)
{
    if (ieq(val, "fast"))     return SPEED_FAST;
    if (ieq(val, "reliable")) return SPEED_RELIABLE;
    return SPEED_BALANCED;
}

static void set_field(loadout_t *lo, const char *key, const char *val)
{
    if (ieq(key, "layout")) {
        lo->layout = layout_from_name(val); lo->has_layout = true;
    } else if (ieq(key, "os") || ieq(key, "target_os")) {
        if (ieq(val, "auto") || ieq(val, "detect")) { lo->os_auto = true; }
        else { lo->os_auto = false; lo->os = os_from_name(val); }
        lo->has_os = true;
    } else if (ieq(key, "speed")) {
        lo->speed = speed_of(val); lo->has_speed = true;
    } else if (ieq(key, "delay") || ieq(key, "defaultdelay") || ieq(key, "default_delay")) {
        long d = atoi(val);
        if (d < 0) d = 0;
        if (d > 60000) d = 60000;   /* same clamp as DOLOS.CFG */
        lo->default_delay_ms = (uint32_t)d; lo->has_delay = true;
    } else if (ieq(key, "pin") || ieq(key, "armpin")) {
        set_pin(lo->arm_pin, sizeof lo->arm_pin, val); lo->has_pin = true;
    } else if (ieq(key, "payload") || ieq(key, "file")) {
        copy_trim(lo->payload, sizeof lo->payload, val); lo->has_payload = true;
    }
    /* unknown keys ignored, like the CFG parser */
}

int loadout_parse(const char *text, loadout_t *out, int max)
{
    if (!text || !out || max <= 0) return 0;
    int count = 0;           /* finished loadouts committed to out[]      */
    bool open = false;       /* are we inside a [section]?                */
    const char *p = text;
    char line[160];

    while (*p) {
        size_t n = 0;
        while (*p && *p != '\n' && n < sizeof(line) - 1) line[n++] = *p++;
        line[n] = 0;
        while (*p && *p != '\n') p++;   /* discard tail of an over-long line */
        if (*p == '\n') p++;

        char *s = line;
        while (*s == ' ' || *s == '\t') s++;
        if (*s == '#' || *s == ';' || *s == 0) continue;   /* comment / blank */

        if (*s == '[') {
            /* A new section. Commit nothing extra - out[count] was zeroed and
             * filled in place as keys arrived; just advance. */
            char *close = strchr(s, ']');
            if (!close) continue;        /* malformed header, skip */
            *close = 0;
            if (count >= max) { open = false; continue; }  /* no room: ignore */
            memset(&out[count], 0, sizeof(out[count]));
            copy_trim(out[count].name, sizeof out[count].name, s + 1);
            if (out[count].name[0] == 0)                   /* [] with no name */
                snprintf(out[count].name, sizeof out[count].name, "Loadout %d", count + 1);
            open = true;
            count++;
            continue;
        }

        if (!open) continue;             /* key before any [section]: ignore */

        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = 0;
        char *key = s, *val = eq + 1;
        char *ke = key + strlen(key);
        while (ke > key && (ke[-1]==' '||ke[-1]=='\t')) *--ke = 0;
        set_field(&out[count - 1], key, val);
    }
    return count;
}

void loadout_apply(const loadout_t *lo, dolos_config_t *c)
{
    if (!lo || !c) return;
    if (lo->has_layout) c->layout = lo->layout;
    if (lo->has_os) { c->os_auto = lo->os_auto; if (!lo->os_auto) c->os = lo->os; }
    if (lo->has_speed) c->speed = lo->speed;
    if (lo->has_delay) c->default_delay_ms = lo->default_delay_ms;
    if (lo->has_pin) {
        strncpy(c->arm_pin, lo->arm_pin, sizeof c->arm_pin - 1);
        c->arm_pin[sizeof c->arm_pin - 1] = 0;
    }
    strncpy(c->loadout, lo->name, sizeof c->loadout - 1);
    c->loadout[sizeof c->loadout - 1] = 0;
}
