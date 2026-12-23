/*
 * dconfig.h - Dolos settings, loaded from /sdcard/DOLOS.CFG (key=value lines).
 *
 * Example DOLOS.CFG:
 *     layout=de           # us | uk | de | fr | es
 *     speed=fast          # fast | balanced | reliable
 *     dryrun=off          # on = preview keystrokes, never send them
 *     defaultdelay=40     # ms between commands unless the payload overrides
 *     armpin=231          # optional: tap-count code to arm (digits 1-9), ""=off
 * Pure C, host-testable.
 */
#ifndef DOLOS_DCONFIG_H
#define DOLOS_DCONFIG_H
#include <stdbool.h>
#include <stdint.h>
#include "layout.h"
#include "ducky.h"   /* target_os_t */

/* The buffer any DOLOS.CFG must fit in, for reading AND writing.
 *
 * Three separate call sites each read the file into their own char[512]. The
 * file outgrew that - a comment header plus the uplink, boot-log and storage
 * settings took it to 691 bytes - so everything past offset 511 was silently
 * dropped, and "speed=reliable" happened to straddle the cut: it was written
 * correctly, truncated on the way back in, and fell back to the default. One
 * constant, used everywhere, with room to grow. */
#define CONFIG_TEXT_MAX 2048

typedef enum { SPEED_FAST = 0, SPEED_BALANCED = 1, SPEED_RELIABLE = 2 } dolos_speed_t;

/* How much of the on-device UI the BOOT button may reach.
 *
 * This is a lock against tinkering, not against the operator: arming, firing
 * and the console are unaffected at every level, and the levels are ordered so
 * a comparison reads naturally (`>= UI_LOCK_FULL`). The lock is deliberately
 * NOT one of the menu items - a lock you can switch off from the screen it
 * locks is not a lock. */
typedef enum {
    UI_LOCK_OFF = 0,   /* everything reachable                              */
    UI_LOCK_MENU,      /* no settings menu; payload can still be switched   */
    UI_LOCK_FULL,      /* no menu and no payload switching: one fixed job   */
} ui_lock_t;

/* "off"/"no"/"false"/"0" -> OFF, "full"/"all" -> FULL, anything truthy or
 * "menu" -> MENU. Unknown values are treated as OFF. */
ui_lock_t   ui_lock_from_name(const char *name);
const char *ui_lock_key(ui_lock_t l);      /* "off" | "menu" | "full" */

typedef struct {
    kb_layout_t   layout;
    target_os_t   os;             /* Unicode input-method target OS */
    /* Work the OS out from how the host enumerates us, instead of trusting a
     * setting nobody remembers to change. A wrong OS silently turns every
     * accented character into rubbish, because the three systems type Unicode
     * in three incompatible ways. */
    bool          os_auto;
    dolos_speed_t speed;
    bool          dry_run;
    uint32_t      default_delay_ms;
    char          arm_pin[9];     /* digits '1'..'9', empty = no PIN */
    /* Name of the named loadout last applied from /sdcard/DOLOS.LDO (see
     * loadout.h), for display only - the loadout's actual settings are already
     * merged into the fields above. Empty = none / hand-configured. Kept 24 to
     * match LOADOUT_NAME_MAX. */
    char          loadout[24];
    uint16_t      usb_vid;        /* 0 = keep Dolos default          */
    uint16_t      usb_pid;
    char          usb_mfr[24];    /* USB manufacturer string         */
    char          usb_product[32];/* USB product string              */
    /* --- wireless console (v0.3) --- */
    bool          wifi_on;        /* start the SoftAP + console?     */
    char          wifi_ssid[32];  /* AP SSID (default Dolos-XXXX)    */
    char          wifi_pass[64];  /* WPA2 passphrase (>=8, required) */
    char          admin_user[24]; /* console admin username          */
    char          admin_pass[32]; /* console admin password (blank = random on LCD) */
    /* Upstream network ("internet pass-through"). Opt-in: joining a network
     * makes this device reachable from it. */
    bool          sta_on;
    char          sta_ssid[33];
    char          sta_pass[64];
    /* Mirror the ESP log to /sdcard/DOLOS_BOOT.LOG. OFF by default: it writes
     * from whatever task logged, and that repeatedly destabilised the device.
     * The core dump in flash is the dependable crash record. */
    bool          bootlog;
    bool          msc_enabled;    /* expose the card to the host at boot */
    uint8_t       msc_partition; /* MBR partition shared by ATTACKMODE STORAGE */
    ui_lock_t     ui_lock;        /* how much of the UI the button may reach   */
    bool          remote_fire;    /* admin default for remote-fire allow (still visible) */
    /* Show the pre-arm Payload Inspector briefing before the first arm (see
     * inspect.h). ON by default: a safety tool should show what it is about to
     * type. Set inspect=off in DOLOS.CFG to keep the old straight-to-ARMED flow. */
    bool          inspect;
    /* USB network gadget (CDC-NCM, see usb_net.h). OFF by default and the most
     * consequential capability on the device: when on, and not in flash mode,
     * the device presents itself to the host as a network and serves DHCP, with
     * an on-screen banner and an audit entry. Enabling it is the admin's arm. */
    bool          allow_net;
} dolos_config_t;

void config_defaults(dolos_config_t *c);

/* Is this a key the parser understands? The console needs to tell "I do not
 * know that setting" apart from "you set it to the value it already had" -
 * reporting the second as an error made valid changes look broken. */
bool config_key_known(const char *key);
void config_parse(const char *text, dolos_config_t *c);   /* merges over defaults */
const char *speed_name(dolos_speed_t s);
/* per-keystroke half-delay (ms) for each speed profile */
uint8_t speed_key_delay_ms(dolos_speed_t s);
#endif
