#include "dolos_test.h"
#include "loadout.h"
#include "dconfig.h"
#include <string.h>

TEST_MAIN_BEGIN
    SUITE("loadout: empty / no sections yields nothing");
    {
        loadout_t lo[LOADOUT_MAX];
        CHECK(loadout_parse("", lo, LOADOUT_MAX) == 0, "empty text = 0");
        CHECK(loadout_parse(NULL, lo, LOADOUT_MAX) == 0, "NULL text = 0");
        CHECK(loadout_parse("# just a comment\n\n; and another\n", lo, LOADOUT_MAX) == 0,
              "comments only = 0");
        CHECK(loadout_parse("layout=us\nos=mac\n", lo, LOADOUT_MAX) == 0,
              "keys before any [section] are ignored");
    }

    SUITE("loadout: a single fully-specified section");
    {
        loadout_t lo[LOADOUT_MAX];
        int n = loadout_parse(
            "[Win Demo]\n"
            "layout = us\n"
            "os = windows\n"
            "speed = balanced\n"
            "delay = 40\n"
            "pin = 231\n"
            "payload = WINDEMO.TXT\n", lo, LOADOUT_MAX);
        CHECK(n == 1, "one loadout, got %d", n);
        CHECK(strcmp(lo[0].name, "Win Demo") == 0, "name trimmed, got '%s'", lo[0].name);
        CHECK(lo[0].has_layout && lo[0].layout == LAYOUT_US, "layout us set");
        CHECK(lo[0].has_os && !lo[0].os_auto && lo[0].os == OS_WINDOWS, "os windows set");
        CHECK(lo[0].has_speed && lo[0].speed == SPEED_BALANCED, "speed balanced set");
        CHECK(lo[0].has_delay && lo[0].default_delay_ms == 40, "delay 40 set");
        CHECK(lo[0].has_pin && strcmp(lo[0].arm_pin, "231") == 0, "pin 231 set");
        CHECK(lo[0].has_payload && strcmp(lo[0].payload, "WINDEMO.TXT") == 0, "payload set");
    }

    SUITE("loadout: unset fields keep their has_ flag false");
    {
        loadout_t lo[LOADOUT_MAX];
        int n = loadout_parse("[OS only]\nos=mac\n", lo, LOADOUT_MAX);
        CHECK(n == 1, "one loadout");
        CHECK(lo[0].has_os, "os flagged");
        CHECK(!lo[0].has_layout, "layout NOT flagged");
        CHECK(!lo[0].has_speed, "speed NOT flagged");
        CHECK(!lo[0].has_delay, "delay NOT flagged");
        CHECK(!lo[0].has_pin, "pin NOT flagged");
        CHECK(!lo[0].has_payload, "payload NOT flagged");
    }

    SUITE("loadout: several sections, counted and named");
    {
        loadout_t lo[LOADOUT_MAX];
        int n = loadout_parse(
            "[ Alpha ]\nos=windows\n"
            "\n# a comment between sections\n"
            "[Bravo]\nos=linux\nspeed=reliable\n"
            "[Charlie]\nos=mac\n", lo, LOADOUT_MAX);
        CHECK(n == 3, "three loadouts, got %d", n);
        CHECK(strcmp(lo[0].name, "Alpha") == 0, "name 0 '%s'", lo[0].name);
        CHECK(strcmp(lo[1].name, "Bravo") == 0, "name 1 '%s'", lo[1].name);
        CHECK(strcmp(lo[2].name, "Charlie") == 0, "name 2 '%s'", lo[2].name);
        CHECK(lo[1].os == OS_LINUX && lo[1].speed == SPEED_RELIABLE, "Bravo linux+reliable");
    }

    SUITE("loadout: os=auto is honoured");
    {
        loadout_t lo[LOADOUT_MAX];
        loadout_parse("[Auto]\nos=auto\n", lo, LOADOUT_MAX);
        CHECK(lo[0].has_os && lo[0].os_auto, "auto sets os_auto, flagged");
    }

    SUITE("loadout: values are clamped/filtered like DOLOS.CFG");
    {
        loadout_t lo[LOADOUT_MAX];
        loadout_parse("[Clamp]\ndelay=999999\npin=9x8y7z0\n", lo, LOADOUT_MAX);
        CHECK(lo[0].default_delay_ms == 60000, "delay clamped to 60000, got %lu",
              (unsigned long)lo[0].default_delay_ms);
        CHECK(strcmp(lo[0].arm_pin, "987") == 0, "pin keeps only digits 1-9, got '%s'", lo[0].arm_pin);
    }

    SUITE("loadout: speed words map, unknown falls to balanced");
    {
        loadout_t lo[LOADOUT_MAX];
        loadout_parse("[a]\nspeed=fast\n[b]\nspeed=reliable\n[c]\nspeed=whatever\n", lo, LOADOUT_MAX);
        CHECK(lo[0].speed == SPEED_FAST, "fast");
        CHECK(lo[1].speed == SPEED_RELIABLE, "reliable");
        CHECK(lo[2].speed == SPEED_BALANCED, "unknown -> balanced");
    }

    SUITE("loadout: overflow past LOADOUT_MAX is dropped, not overrun");
    {
        /* Build more sections than the array holds. */
        char big[1024]; int off = 0;
        for (int i = 0; i < LOADOUT_MAX + 5; i++)
            off += snprintf(big + off, sizeof(big) - off, "[L%d]\nos=windows\n", i);
        loadout_t lo[LOADOUT_MAX];
        int n = loadout_parse(big, lo, LOADOUT_MAX);
        CHECK(n == LOADOUT_MAX, "capped at LOADOUT_MAX, got %d", n);
        CHECK(strcmp(lo[0].name, "L0") == 0, "first kept");
        CHECK(strcmp(lo[LOADOUT_MAX - 1].name, "L7") == 0, "last slot is L7, got '%s'",
              lo[LOADOUT_MAX - 1].name);
    }

    SUITE("loadout: unnamed and malformed headers");
    {
        loadout_t lo[LOADOUT_MAX];
        int n = loadout_parse("[]\nos=mac\n", lo, LOADOUT_MAX);
        CHECK(n == 1 && strcmp(lo[0].name, "Loadout 1") == 0, "[] gets a default name, got '%s'",
              lo[0].name);
        n = loadout_parse("[NoClose\nos=mac\n[Good]\nos=linux\n", lo, LOADOUT_MAX);
        CHECK(n == 1 && strcmp(lo[0].name, "Good") == 0, "malformed header skipped, got '%s'",
              lo[0].name);
    }

    SUITE("loadout_apply: merges set fields, records the name");
    {
        dolos_config_t c; config_defaults(&c);
        c.layout = LAYOUT_US; c.speed = SPEED_FAST;
        loadout_t lo[LOADOUT_MAX];
        loadout_parse("[Mac Job]\nlayout=de\nos=mac\nspeed=reliable\ndelay=60\npin=12\n",
                      lo, LOADOUT_MAX);
        loadout_apply(&lo[0], &c);
        CHECK(c.layout == LAYOUT_DE, "layout merged");
        CHECK(!c.os_auto && c.os == OS_MAC, "os merged, auto off");
        CHECK(c.speed == SPEED_RELIABLE, "speed merged");
        CHECK(c.default_delay_ms == 60, "delay merged");
        CHECK(strcmp(c.arm_pin, "12") == 0, "pin merged");
        CHECK(strcmp(c.loadout, "Mac Job") == 0, "name recorded in config");
    }

    SUITE("loadout_apply: leaves unset and out-of-scope fields alone");
    {
        dolos_config_t c; config_defaults(&c);
        c.speed = SPEED_RELIABLE;           /* not set by the loadout */
        c.wifi_on = true; c.remote_fire = true; c.msc_enabled = true;
        strcpy(c.wifi_ssid, "KeepMe");
        loadout_t lo[LOADOUT_MAX];
        loadout_parse("[Layout only]\nlayout=fr\n", lo, LOADOUT_MAX);
        loadout_apply(&lo[0], &c);
        CHECK(c.layout == LAYOUT_FR, "layout changed");
        CHECK(c.speed == SPEED_RELIABLE, "unset speed untouched");
        CHECK(c.wifi_on, "wifi_on untouched (out of scope)");
        CHECK(c.remote_fire, "remote_fire untouched (out of scope)");
        CHECK(c.msc_enabled, "msc untouched (out of scope)");
        CHECK(strcmp(c.wifi_ssid, "KeepMe") == 0, "wifi_ssid untouched");
    }

    SUITE("loadout_apply: os=auto sets auto without clobbering the current os");
    {
        dolos_config_t c; config_defaults(&c);
        c.os_auto = false; c.os = OS_LINUX;
        loadout_t lo[LOADOUT_MAX];
        loadout_parse("[Auto]\nos=auto\n", lo, LOADOUT_MAX);
        loadout_apply(&lo[0], &c);
        CHECK(c.os_auto, "auto turned on");
        CHECK(c.os == OS_LINUX, "previous os preserved under auto");
    }
TEST_MAIN_END
