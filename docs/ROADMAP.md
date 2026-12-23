# Dolos roadmap — mining P4wnP1 A.L.O.A. for the next capabilities

*Drafted 2026-12-22. Planning only — nothing here is built yet. This document
compares Dolos against the P4wnP1 A.L.O.A. engine/panel feature set and lays out
a prioritized, safety-gated path to "the best" authorized-testing BadUSB device
on the ESP32-S3-GEEK.*

> **Authorized security testing only.** Every feature below inherits Dolos's
> existing ethics/legal posture (see `README.md`). Nothing here weakens the
> safety model; several items deliberately strengthen it.

---

## 1. Where Dolos stands today (v0.8.1)

Everything on the original roadmap is shipped, host-tested (225 checks + a
sanitized fuzz suite), and released. In brief:

- **DuckyScript engine** — `STRING/STRINGLN`, `DELAY/DEFAULTDELAY`, modifier
  combos, F-keys, arrows, `REPEAT`, mouse, media, `UNICODE`, 10 layouts.
- **Composite USB** — keyboard + mouse + consumer **+ mass storage**
  (`ATTACKMODE HID STORAGE`, one confined partition).
- **Safety state machine** — boots SAFE, two-stage BOOT arming + 3·2·1
  countdown, tap-abort, arm-timeout, optional arm-PIN, flash-mode escape hatch.
- **Payload linter** — broken payloads cannot be armed.
- **Dry-run**, **multi-payload picker**, **target-OS profiles**, **speed
  profiles**, **audit log**, **LED exfil**, **configurable USB identity**.
- **Secure wireless console** — WPA2 SoftAP, RBAC, PBKDF2, CSRF, lockout,
  sessions; **admin-gated, never-covert remote fire**; join QR; factory reset;
  flash-encryption / Secure Boot hardening; UI-lock levels.

So Dolos is not missing table stakes. "Make it the best" = add the *right* next
capabilities, each one earning its place against the invariants below.

---

## 2. Invariants — every feature must pass these

These are the reason Dolos is trustworthy. A feature that cannot satisfy them
does not ship, no matter how capable.

1. **Boots SAFE, sends/serves nothing until a human acts at the device.**
2. **No covert action.** Any capability that touches a host beyond enumerating
   must raise a persistent on-LCD banner and be logged to the audit trail.
   (The console's `REMOTE FIRE ARMED` banner is the template.)
3. **Readable, auditable payloads/config** — plain text on SD, no hidden blobs.
4. **Pure-C, host-tested core first.** New logic lands in `components/*` with
   zero hardware deps and its own suite in `test/host`, proven to FAIL on the
   pre-fix code, before any device glue.
5. **Honesty over bravado.** The device reports what it did, never what it
   hopes happened — it cannot know the host accepted a keystroke, a mount, or a
   packet, and it says so.
6. **Flash-mode escape hatch stays sacred** — hold BOOT while plugging in and
   no offensive function (HID, storage, or network) ever initializes.

---

## 3. Feature backlog (prioritized)

### P0 — Payload Inspector / "Rehearsal"
*The clearest win, and the one P4wnP1 is building right now
(`docs/PAYLOAD-STUDIO.md`: Inspector + Rehearsal).*

**What:** before a payload can be armed, Dolos shows a one-screen **summary of
what it will do** — not just "valid/invalid" (today's linter), but:
- target OS + layout it was written for (from `os=`/`layout=` or a `//`/`REM`
  header), and whether that matches the device's current setting;
- **keystroke count** and **estimated runtime** at the active speed profile;
- a plain-words list of **flagged lines** — `GUI r` launchers, `powershell
  -enc`/`-w hidden`, `curl`/`iwr`/`certutil` downloaders, `ATTACKMODE STORAGE`,
  `reg`/`sudo`/`rm`/`format`, clipboard and credential prompts;
- an **honest count of lines it cannot statically resolve** (e.g. runtime-built
  strings), shown as "N lines can't be previewed", never hidden.

**Why it fits:** it is the literal expression of Dolos's tagline — *you always
see exactly what it's doing*. It converts the existing pass/fail linter into a
pre-arm briefing. It is the single feature most aligned with the safety model.

**Where it lives:** a new pure module `components/ducky/inspect.{c,h}` — strings
in, a `payload_summary_t` out, no SD/USB/LVGL — modeled on P4wnP1's planned
`service/hidscript.{h,cpp}`. The `payload_summary_t` carries title/category,
target OS, layout, keystroke count, est. ms, a bounded list of flagged lines
(category + line number + the line), and `unresolved_lines`. Danger lines are
**flagged, never blocked** — consistent with the current ethos (the linter
blocks only *broken* payloads; a dangerous-but-valid payload is the operator's
call). Device glue: a new INSPECT screen in `components/ui/dui.c` shown between
"payload selected" and the first arm hold; also surfaced in the web console
before a remote fire.

**Tests:** `test/host/test_inspect.c` — keystroke/runtime math, each flag class,
the unresolved-line counter, header parsing, over-long/garbage inputs. Reuses
the lint/dscript fixtures.

**Effort:** small–medium, no new hardware, purely additive. **Recommended first
build once we start coding.**

---

### P1 — USB network gadget (gated, visible) — *owner: on the table*
*P4wnP1's standout capability. The owner has put this in scope as a **gated,
visible-only** feature — it must obey §2, especially invariants 1, 2 and 6.*

**What:** Dolos adds a USB-Ethernet function (TinyUSB `net` device: CDC-ECM for
mac/Linux, RNDIS for Windows, or NCM) bridged to an ESP-IDF **lwIP** netif, so
the host sees a wired adapter. On top of that link, a **small, honest** services
stack:
- **DHCP server + DNS** handing the host an address and steering name lookups —
  the basis of a captive portal or a controlled-resolver test;
- **LLMNR / NBNS / mDNS responder** (name-poisoning) to capture auth attempts a
  host makes to "nearby" names — the ESP32-S3 can do this; it is the credible
  core of a Responder-style capture;
- a **capture/exfil sink** that writes what it sees to `LOOT.TXT` on the
  device's own partition (far richer than LED exfil), viewable in the console.

**Hard scope limits (what the S3 will *not* pretend to be):** no SMB/NTLM
*relay*, no full Responder (RAM won't allow it), no man-in-the-middle of the
host's real uplink (the gadget *is* the only link the host sees on this
adapter). We plan the feasible 80%, and the README says plainly what is out.

**Safety gating (non-negotiable):**
- Never on at boot. Armed only by the same physical two-stage BOOT hold, or
  admin-gated from the console exactly like remote fire.
- Persistent LCD banner **`NETWORK GADGET ACTIVE`** for the entire time the
  function is up, plus an audit-log entry at raise and tear-down.
- Honest status: the screen shows link state and capture counts, never a claim
  that a captured value is valid.
- Flash-mode still suppresses it entirely (invariant 6).

**Where it lives:** pure-C protocol handlers in a new `components/netcap/`
(DHCP/DNS/LLMNR/NBNS parsers + responder logic, host-tested against captured
packet fixtures). Device glue in `main/usb_net.c` (TinyUSB net class + lwIP
bridge) and a NETWORK state in the safety machine.

**Feasibility note (honest):** TinyUSB's net-device class + ESP-IDF lwIP is a
known-good combination on the S3; DHCP/DNS/LLMNR/NBNS are small, well-specified
protocols that fit comfortably in PSRAM. This is real, not aspirational — but it
is the **largest** item here and the one that most changes Dolos's character, so
it is sequenced after P0 and gets its own security review.

**Tests:** `test/host/test_netcap.c` — parse/respond for each protocol against
recorded request bytes, bounds on every field, the "never claim validity" rule.

---

### P2 — Named loadouts / profiles
*P4wnP1 "loadouts".*

**What:** replace the single `DOLOS.CFG` with **named profiles** (e.g.
`WIN-RECON`, `MAC-DEMO`) each pinning layout + target OS + speed + default
payload + which functions are enabled. Switchable from the on-screen picker and
the console; the active profile shows on the SAFE screen.

**Where:** extend `components/ducky/dconfig.c` to a profile list (`*.CFG` on SD,
or sections in one file); picker/menu glue in `dui.c`/`menu.c`.
**Tests:** extend `test_config.c`. **Effort:** small–medium. Pairs naturally
with the inspector (a profile can pin "inspect-before-arm = required").

---

### P3 — Mass-storage image swap / eject
*P4wnP1 swaps and ejects disk images at runtime.*

**What:** instead of one static SHARE partition, let a payload or the operator
select among several disk **images** on the device partition and present the
chosen one; support an explicit **eject** (host loses the medium) and swap,
mirroring P4wnP1's `forced_eject` behavior. Keeps the sector-confinement
guarantee.

**Where:** `main/usb_msc.c` + a small image-table module; console/menu glue.
**Effort:** medium (storage code is fiddly and must stay corruption-safe — the
"firmware stops touching the card while shared" rule is load-bearing).

---

### Smaller / already-named items
- **Per-device HTTPS console** — already Dolos's stated "next up"; transport is
  WPA2-only today. Worth doing before the network gadget widens the attack
  surface.
- **Payload encryption at rest** — already "next up".
- **DuckyScript compatibility pass** — adopt a few common Hak5 extended commands
  (`WAIT_FOR_*`, `HOLD`/`RELEASE` already exist, `LED`, `BUTTON_DEF`) for payload
  portability; pure engine work, cheap, host-tested.

---

## 4. Suggested sequencing

| Milestone | Contents | Why this order |
|---|---|---|
| **v0.9** | P0 Payload Inspector / Rehearsal | Highest value, lowest risk, purely additive, strengthens the safety story. |
| **v0.10** | P2 named loadouts + DuckyScript compat pass | Small wins that make everything after easier to configure and test. |
| **v0.11** | Per-device HTTPS console | Harden transport *before* the network gadget widens exposure. |
| **v0.12** | P1 USB network gadget (gated, visible) — own security review | The big capability, landed on a hardened base with the Inspector in place. |
| **v0.13** | P3 mass-storage image swap/eject | Independent; can slot earlier if a test calls for it. |

---

## 5. Open decisions for the owner

1. **Inspector: required or optional?** Should arming be *blocked* until the
   operator has seen the Inspector screen at least once per payload (a per-
   profile `inspect=require`), or is it an always-shown briefing they can hold
   through? (Recommend: shown by default, `inspect=require` available.)
2. **Network gadget default class** — CDC-ECM (clean on mac/Linux) vs RNDIS
   (needed for stock Windows) vs NCM. Probably auto by `os=`, but confirm.
3. **Network gadget scope ceiling** — confirm the hard limits in P1 (no relay,
   no full Responder, no real-uplink MITM) are the right line to advertise.
4. **Loot handling** — captures to `LOOT.TXT` in cleartext on the device
   partition, or encrypted at rest (ties into the payload-encryption item)?
5. **Where this roadmap lives long-term** — this file in `docs/`, or also a
   tracked set of GitHub issues/milestones? (I won't push or create anything
   until you ask.)

---

*Next physical step (device is on `/dev/cu.usbmodem11101`, flash mode): once a
feature is chosen, build the host tests first (`make -C test/host`), then
`idf.py set-target esp32s3 && idf.py build`, and flash over that port while it
still enumerates as serial.*
