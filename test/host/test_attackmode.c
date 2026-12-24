#include "dolos_test.h"
#include "ducky.h"

TEST_MAIN_BEGIN

SUITE("attackmode: bare ATTACKMODE defaults to HID");
{
    ducky_state_t st; ducky_state_init(&st);
    ducky_action_t out[4];
    int n = ducky_parse_line(&st, "ATTACKMODE", out, 4);
    CHECK(n == 1, "expected 1 action, got %d", n);
    CHECK(out[0].kind == DUCKY_SPECIAL, "kind is SPECIAL");
    CHECK(out[0].special == DSP_ATTACKMODE_HID, "default is HID");
}

SUITE("attackmode: ATTACKMODE HID");
{
    ducky_state_t st; ducky_state_init(&st);
    ducky_action_t out[4];
    int n = ducky_parse_line(&st, "ATTACKMODE HID", out, 4);
    CHECK(n == 1, "one action");
    CHECK(out[0].special == DSP_ATTACKMODE_HID, "HID");
}

SUITE("attackmode: ATTACKMODE STORAGE exposes the default partition");
{
    ducky_state_t st; ducky_state_init(&st);
    ducky_action_t out[4];
    int n = ducky_parse_line(&st, "ATTACKMODE STORAGE", out, 4);
    CHECK(n == 1, "one action");
    CHECK(out[0].special == DSP_ATTACKMODE_STORAGE, "STORAGE (no select)");
}

SUITE("attackmode: ATTACKMODE STORAGE 2 selects partition 2");
{
    ducky_state_t st; ducky_state_init(&st);
    ducky_action_t out[4];
    int n = ducky_parse_line(&st, "ATTACKMODE STORAGE 2", out, 4);
    CHECK(n == 1, "one action");
    CHECK(out[0].special == DSP_ATTACKMODE_STORAGE_SEL, "STORAGE_SEL");
    CHECK(out[0].part_idx == 2, "partition index 2");
}

SUITE("attackmode: ATTACKMODE STORAGE 0 selects partition 0");
{
    ducky_state_t st; ducky_state_init(&st);
    ducky_action_t out[4];
    int n = ducky_parse_line(&st, "ATTACKMODE STORAGE 0", out, 4);
    CHECK(n == 1, "one action");
    CHECK(out[0].special == DSP_ATTACKMODE_STORAGE_SEL, "STORAGE_SEL");
    CHECK(out[0].part_idx == 0, "partition index 0");
}

SUITE("attackmode: ATTACKMODE NET arms the network");
{
    ducky_state_t st; ducky_state_init(&st);
    ducky_action_t out[4];
    int n = ducky_parse_line(&st, "ATTACKMODE NET", out, 4);
    CHECK(n == 1, "one action");
    CHECK(out[0].special == DSP_ATTACKMODE_NET, "NET");
}

SUITE("attackmode: ATTACKMODE NETWORK is an alias for NET");
{
    ducky_state_t st; ducky_state_init(&st);
    ducky_action_t out[4];
    int n = ducky_parse_line(&st, "ATTACKMODE NETWORK", out, 4);
    CHECK(n == 1, "one action");
    CHECK(out[0].special == DSP_ATTACKMODE_NET, "NETWORK -> NET");
}

SUITE("attackmode: ATTACKMODE OFF disables everything");
{
    ducky_state_t st; ducky_state_init(&st);
    ducky_action_t out[4];
    int n = ducky_parse_line(&st, "ATTACKMODE OFF", out, 4);
    CHECK(n == 1, "one action");
    CHECK(out[0].special == DSP_ATTACKMODE_OFF, "OFF");
}

SUITE("attackmode: compound ATTACKMODE HID STORAGE emits two actions");
{
    ducky_state_t st; ducky_state_init(&st);
    ducky_action_t out[4];
    int n = ducky_parse_line(&st, "ATTACKMODE HID STORAGE", out, 4);
    CHECK(n == 2, "two actions, got %d", n);
    CHECK(out[0].special == DSP_ATTACKMODE_STORAGE, "first is STORAGE");
    CHECK(out[1].special == DSP_ATTACKMODE_HID, "second is HID");
}

SUITE("attackmode: compound ATTACKMODE HID STORAGE NET emits three actions");
{
    ducky_state_t st; ducky_state_init(&st);
    ducky_action_t out[4];
    int n = ducky_parse_line(&st, "ATTACKMODE HID STORAGE NET", out, 4);
    CHECK(n == 3, "three actions, got %d", n);
    CHECK(out[0].special == DSP_ATTACKMODE_STORAGE, "STORAGE first");
    CHECK(out[1].special == DSP_ATTACKMODE_NET, "NET second");
    CHECK(out[2].special == DSP_ATTACKMODE_HID, "HID third");
}

SUITE("attackmode: compound ATTACKMODE STORAGE 3 NET");
{
    ducky_state_t st; ducky_state_init(&st);
    ducky_action_t out[4];
    int n = ducky_parse_line(&st, "ATTACKMODE STORAGE 3 NET", out, 4);
    CHECK(n == 2, "two actions, got %d", n);
    CHECK(out[0].special == DSP_ATTACKMODE_STORAGE_SEL, "STORAGE_SEL");
    CHECK(out[0].part_idx == 3, "partition 3");
    CHECK(out[1].special == DSP_ATTACKMODE_NET, "NET");
}

SUITE("attackmode: WAIT_FOR_STORAGE_ACTIVITY parses as a real special");
{
    ducky_state_t st; ducky_state_init(&st);
    ducky_action_t out[4];
    int n = ducky_parse_line(&st, "WAIT_FOR_STORAGE_ACTIVITY", out, 4);
    CHECK(n == 1, "one action");
    CHECK(out[0].kind == DUCKY_SPECIAL, "kind is SPECIAL");
    CHECK(out[0].special == DSP_WAIT_STORAGE_ACT, "WAIT_STORAGE_ACT");
}

SUITE("attackmode: WAIT_FOR_STORAGE_INACTIVITY parses correctly");
{
    ducky_state_t st; ducky_state_init(&st);
    ducky_action_t out[4];
    int n = ducky_parse_line(&st, "WAIT_FOR_STORAGE_INACTIVITY", out, 4);
    CHECK(n == 1, "one action");
    CHECK(out[0].special == DSP_WAIT_STORAGE_INACT, "WAIT_STORAGE_INACT");
}

SUITE("attackmode: partition > 3 falls back to plain STORAGE");
{
    ducky_state_t st; ducky_state_init(&st);
    ducky_action_t out[4];
    int n = ducky_parse_line(&st, "ATTACKMODE STORAGE 5", out, 4);
    CHECK(n == 1, "one action");
    CHECK(out[0].special == DSP_ATTACKMODE_STORAGE, "out-of-range -> plain STORAGE");
}

TEST_MAIN_END
