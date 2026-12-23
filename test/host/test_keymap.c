#include "dolos_test.h"
#include "ducky.h"
#include "hid_keys.h"

TEST_MAIN_BEGIN
    uint8_t k, m;

    SUITE("keymap: letters, shift, digits");
    {
        CHECK(hid_from_ascii('a', &k, &m) && k == HID_KEY_A && m == 0, "a -> A, no shift");
        CHECK(hid_from_ascii('A', &k, &m) && k == HID_KEY_A && m == HID_MOD_LSHIFT, "A -> A+shift");
        CHECK(hid_from_ascii('z', &k, &m) && k == HID_KEY_A + 25, "z is A+25");
        CHECK(hid_from_ascii('1', &k, &m) && k == HID_KEY_1 && m == 0, "1 no shift");
        CHECK(hid_from_ascii('0', &k, &m) && k == HID_KEY_0, "0 key");
    }

    SUITE("keymap: shifted punctuation lands on the right base key");
    {
        CHECK(hid_from_ascii('!', &k, &m) && k == HID_KEY_1 && m == HID_MOD_LSHIFT, "! = shift+1");
        CHECK(hid_from_ascii(')', &k, &m) && k == HID_KEY_0 && m == HID_MOD_LSHIFT, ") = shift+0");
        CHECK(hid_from_ascii('/', &k, &m) && k == HID_KEY_SLASH && m == 0, "/ no shift");
        CHECK(hid_from_ascii('?', &k, &m) && k == HID_KEY_SLASH && m == HID_MOD_LSHIFT, "? = shift+/");
        CHECK(hid_from_ascii(' ', &k, &m) && k == HID_KEY_SPACE, "space maps");
        CHECK(!hid_from_ascii('\x01', &k, &m), "control byte is unmapped");
    }

    SUITE("keymap: modifiers + named keys");
    {
        CHECK(hid_modifier("CTRL", &m) && m == HID_MOD_LCTRL, "CTRL");
        CHECK(hid_modifier("control", &m) && m == HID_MOD_LCTRL, "control (case-insensitive alias)");
        CHECK(hid_modifier("GUI", &m) && m == HID_MOD_LGUI, "GUI");
        CHECK(hid_modifier("WINDOWS", &m) && m == HID_MOD_LGUI, "WINDOWS = GUI");
        CHECK(!hid_modifier("BANANA", &m), "unknown is not a modifier");
        CHECK(hid_named_key("ENTER", &k) && k == HID_KEY_ENTER, "ENTER");
        CHECK(hid_named_key("F5", &k) && k == HID_KEY_F1 + 4, "F5");
        CHECK(hid_named_key("DEL", &k) && k == HID_KEY_DELETE, "DEL alias");
        /* F13-F24 are real HID usages (0x68-0x73); F25 is where the row ends. */
        CHECK(hid_named_key("F13", &k) && k == 0x68, "F13 = 0x68");
        CHECK(hid_named_key("F24", &k) && k == 0x73, "F24 = 0x73");
        CHECK(!hid_named_key("F25", &k), "F25 is past the end of the row");
        CHECK(!hid_named_key("F0", &k), "there is no F0");
        /* Found by fuzzing: "F999999999" overflowed int while accumulating the
         * digits, which is undefined behaviour - the result could land inside
         * 1..24 and press a function key the payload never asked for. The
         * digits come from payload text, so this is reachable from the card. */
        CHECK(!hid_named_key("F999999999", &k), "an absurd F number is refused, not overflowed");
        CHECK(!hid_named_key("F2147483647", &k), "INT_MAX worth of digits is refused");
        CHECK(!hid_named_key("F00000000000000000025", &k), "leading zeros do not overflow either");
        CHECK(hid_named_key("F012", &k) && k == (HID_KEY_F1 + 11), "but F012 is still F12");
    }

    SUITE("keymap: broad DuckyScript modifier aliases");
    {
        /* Left-hand extras */
        CHECK(hid_modifier("SUPER", &m) && m == HID_MOD_LGUI, "SUPER = GUI (Linux)");
        CHECK(hid_modifier("OPTION", &m) && m == HID_MOD_LALT, "OPTION = ALT (mac)");
        /* Right-hand modifiers now exist as distinct bits */
        CHECK(hid_modifier("RCTRL", &m) && m == HID_MOD_RCTRL, "RCTRL");
        CHECK(hid_modifier("RCONTROL", &m) && m == HID_MOD_RCTRL, "RCONTROL alias");
        CHECK(hid_modifier("RSHIFT", &m) && m == HID_MOD_RSHIFT, "RSHIFT");
        CHECK(hid_modifier("RALT", &m) && m == HID_MOD_RALT, "RALT");
        CHECK(hid_modifier("ALTGR", &m) && m == HID_MOD_RALT, "ALTGR = right Alt");
        CHECK(hid_modifier("RGUI", &m) && m == HID_MOD_RGUI, "RGUI");
        CHECK(hid_modifier("RWIN", &m) && m == HID_MOD_RGUI, "RWIN alias");
        /* The left and right halves are genuinely different bits */
        CHECK(HID_MOD_LCTRL != HID_MOD_RCTRL && HID_MOD_LGUI != HID_MOD_RGUI,
              "left and right modifiers are distinct bits");
    }

    SUITE("keymap: broad DuckyScript named-key aliases");
    {
        /* Hak5's own key reference spells it SCROLLOCK (one L) */
        CHECK(hid_named_key("SCROLLOCK", &k) && k == HID_KEY_SCROLLLOCK, "SCROLLOCK (Hak5 spelling)");
        CHECK(hid_named_key("SCROLLLOCK", &k) && k == HID_KEY_SCROLLLOCK, "SCROLLLOCK still works");
        CHECK(hid_named_key("SPACEBAR", &k) && k == HID_KEY_SPACE, "SPACEBAR = SPACE");
        CHECK(hid_named_key("APPLICATION", &k) && k == HID_KEY_APPLICATION, "APPLICATION = MENU");
        CHECK(hid_named_key("CONTEXT", &k) && k == HID_KEY_APPLICATION, "CONTEXT = MENU");
        CHECK(hid_named_key("PRTSCN", &k) && k == HID_KEY_PRTSCR, "PRTSCN = PrintScreen");
        CHECK(hid_named_key("SYSRQ", &k) && k == HID_KEY_PRTSCR, "SYSRQ = PrintScreen");
        CHECK(hid_named_key("NUM_LOCK", &k) && k == HID_KEY_NUMLOCK, "NUM_LOCK alias");
        /* and the originals are untouched */
        CHECK(hid_named_key("SPACE", &k) && k == HID_KEY_SPACE, "SPACE unchanged");
        CHECK(hid_named_key("MENU", &k) && k == HID_KEY_APPLICATION, "MENU unchanged");
    }
TEST_MAIN_END
