/*
 * loadout.h - named "mission" profiles, loaded from /sdcard/DOLOS.LDO.
 *
 * The device has one DOLOS.CFG, but an operator often carries several jobs: a
 * Windows demo in US layout at balanced speed, a Mac exfil in reliable speed,
 * and so on. A loadout is a named bundle that overrides a *subset* of the live
 * config and optionally names which payload to select - so switching mission is
 * one gesture instead of walking the whole settings menu.
 *
 * INI form (one section per loadout):
 *
 *     [Win Demo]
 *     layout  = us
 *     os      = windows
 *     speed   = balanced
 *     payload = WINDEMO.TXT
 *
 *     [Mac Exfil]
 *     os      = macos
 *     speed   = reliable
 *     delay   = 60
 *     pin     = 231
 *     payload = MACEXFIL.TXT
 *
 * DELIBERATELY out of scope: Wi-Fi/console, USB identity, mass storage, the UI
 * lock. Those are device settings, not per-engagement, and keeping them out
 * means picking a loadout can never silently bring up the console or change how
 * the device enumerates to a host. A loadout only ever changes what gets typed
 * and how fast - never the device's posture. Pure C, host-testable.
 */
#ifndef DOLOS_LOADOUT_H
#define DOLOS_LOADOUT_H

#include <stdbool.h>
#include <stdint.h>
#include "dconfig.h"

#ifdef __cplusplus
extern "C" {
#endif

#define LOADOUT_MAX         8    /* most profiles DOLOS.LDO may hold          */
#define LOADOUT_NAME_MAX    24   /* keep in step with dolos_config_t.loadout  */
#define LOADOUT_PAYLOAD_MAX 32   /* SD 8.3+LFN name, matches the picker        */

/* A field is applied only when its has_* flag is set, so a loadout may change
 * just the OS and leave everything else exactly as the operator had it. */
typedef struct {
    char          name[LOADOUT_NAME_MAX];
    kb_layout_t   layout;             bool has_layout;
    target_os_t   os; bool os_auto;   bool has_os;
    dolos_speed_t speed;              bool has_speed;
    uint32_t      default_delay_ms;  bool has_delay;
    char          arm_pin[9];        bool has_pin;    /* digits '1'..'9', ""=clear */
    char          payload[LOADOUT_PAYLOAD_MAX]; bool has_payload;
} loadout_t;

/* Parse DOLOS.LDO text into out[0..max). Returns the count found (<= max).
 * A `[Name]` line opens a loadout; key=value lines set its fields; blank lines
 * and #/; comments are skipped; keys before the first `[Name]` are ignored;
 * sections past `max` are dropped. Recognised keys (case-insensitive):
 * layout, os|target_os (value may be auto), speed, delay|defaultdelay,
 * pin|armpin, payload|file. Unknown keys are ignored, like the CFG parser. */
int  loadout_parse(const char *text, loadout_t *out, int max);

/* Apply a loadout's set fields over the live config and record its name in
 * c->loadout (so the menu can show which is active). Does NOT change the SD
 * payload selection - the caller owns the payload list; read lo->payload and
 * lo->has_payload to do that on the device side. */
void loadout_apply(const loadout_t *lo, dolos_config_t *c);

#ifdef __cplusplus
}
#endif
#endif /* DOLOS_LOADOUT_H */
