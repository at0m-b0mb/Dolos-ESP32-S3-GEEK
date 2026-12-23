/*
 * usb_net.h - the P1 gated USB network gadget (CDC-NCM).
 *
 * The NCM interface is always present in the USB descriptor (see usb_hid.c),
 * but the link is DOWN until an operator arms it: no IP is served, no DHCP, no
 * route, so the host sees an Ethernet adapter that never comes up. Arming is an
 * explicit, on-screen, audit-logged act and is refused in flash mode. This is
 * the transport only - passive capture (DHCP/DNS/LLMNR names) is a later step.
 */
#pragma once
#include <stdbool.h>

/* Install the NCM net class and create the (down) network interface. Safe to
 * call once at boot even when the gadget will never be armed; it brings no link
 * up by itself. No-op build-time when NCM is not compiled in. */
void usb_net_init(void);

/* Bring the link up: start the interface and its DHCP server so a plugged-in
 * host gets an address and routes the device as gateway. Returns false if NCM
 * is not built in, init failed, or it is already active. The CALLER is
 * responsible for the gate (admin allowed it, not flash mode) and the audit
 * entry - this function only moves the link. */
bool usb_net_activate(void);

/* Bring the link down: stop DHCP and the interface. The descriptor interface
 * stays, so the adapter remains visible but inert. */
void usb_net_deactivate(void);

bool usb_net_is_active(void);     /* link is up right now                     */
bool usb_net_available(void);     /* NCM is compiled into this firmware       */
const char *usb_net_gateway_ip(void); /* the gateway/console address to show  */
