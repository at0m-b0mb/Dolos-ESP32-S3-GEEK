#include "usb_net.h"
#include "sdkconfig.h"
#include "esp_log.h"

static const char *TAG = "usb_net";

#define DOLOS_NET_GW "10.13.37.1"   /* device address; DHCP hands host .2+     */

/* Guard on the sdkconfig symbol, not CFG_TUD_NCM: sdkconfig.h is included above,
 * whereas CFG_TUD_NCM only exists once tinyusb.h (below) is pulled in - testing
 * it here would always read 0 and compile out the whole gadget. */
#if CONFIG_TINYUSB_NET_MODE_NCM

#include <string.h>
#include "tinyusb.h"
#include "tinyusb_net.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_mac.h"
#include "esp_random.h"

static esp_netif_t *s_netif;
static bool         s_inited;
static bool         s_active;
static uint8_t      s_mac[6];

/* host -> device frame: hand it to the lwIP stack, but only while armed. When
 * the link is down we silently drop, so a host that keeps a stale adapter up
 * cannot reach the device. tinyusb owns `buffer` for the call only; the eth
 * netstack copies it synchronously, so we pass eb = NULL and never free it. */
static esp_err_t on_usb_recv(void *buffer, uint16_t len, void *ctx)
{
    (void)ctx;
    if (s_active && s_netif) {
        esp_netif_receive(s_netif, buffer, len, NULL);
    }
    return ESP_OK;
}

/* device -> host frame: esp_netif owns `buffer` until we return, and
 * tinyusb_net_send_sync copies it into an NTB before returning, so we pass no
 * free callback and let esp_netif reclaim it. A short timeout keeps a stalled
 * host from blocking the TCP/IP task. */
static esp_err_t netif_transmit(void *h, void *buffer, size_t len)
{
    (void)h;
    if (!s_active) return ESP_OK;
    tinyusb_net_send_sync(buffer, (uint16_t)len, NULL, pdMS_TO_TICKS(100));
    return ESP_OK;
}

static void netif_free_rx(void *h, void *buffer) { (void)h; (void)buffer; }

void usb_net_init(void)
{
    if (s_inited) return;

    /* esp_netif_new() needs the TCP/IP stack and the default event loop up
     * first. The Wi-Fi console also does this, but it runs after us and only
     * when enabled, so we cannot lean on it: do it here. esp_netif_init() is
     * idempotent, and a default event loop that already exists reports
     * INVALID_STATE, which is fine - the console's own guard tolerates the same
     * both ways round. */
    esp_netif_init();
    esp_err_t ev = esp_event_loop_create_default();
    if (ev != ESP_OK && ev != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "event loop failed (%d) - gadget unavailable", ev);
        return;
    }

    /* A stable, locally-administered MAC (the 0x02 bit), random in the low
     * bytes so two Dolos units on one host do not collide. tinyusb_net_init
     * writes the matching 12-hex string into descriptor slot 6 for us. */
    esp_read_mac(s_mac, ESP_MAC_WIFI_SOFTAP);
    s_mac[0] = 0x02;

    const tinyusb_net_config_t ncfg = {
        .on_recv_callback = on_usb_recv,
        .free_tx_buffer = NULL,
        .user_context = NULL,
    };
    memcpy((void *)ncfg.mac_addr, s_mac, 6);
    if (tinyusb_net_init(TINYUSB_USBDEV_0, &ncfg) != ESP_OK) {
        ESP_LOGE(TAG, "tinyusb_net_init failed - gadget unavailable");
        return;
    }

    /* The interface: its own /24, DHCP server, but created DOWN. No AUTOUP, so
     * nothing comes up until usb_net_activate() drives start+connected. */
    esp_netif_ip_info_t ip = {0};
    ip.ip.addr      = esp_ip4addr_aton(DOLOS_NET_GW);
    ip.gw.addr      = esp_ip4addr_aton(DOLOS_NET_GW);
    ip.netmask.addr = esp_ip4addr_aton("255.255.255.0");

    esp_netif_inherent_config_t base = {
        .flags = ESP_NETIF_DHCP_SERVER,
        .ip_info = &ip,
        .if_key = "DOLOS_USB",
        .if_desc = "usbnet",
        .route_prio = 10,
    };
    esp_netif_config_t cfg = {
        .base = &base,
        .driver = NULL,
        .stack = ESP_NETIF_NETSTACK_DEFAULT_ETH,
    };
    s_netif = esp_netif_new(&cfg);
    if (!s_netif) { ESP_LOGE(TAG, "esp_netif_new failed"); return; }

    /* A fully custom io driver: there is no driver object to attach, so wire the
     * transmit path straight onto the netif. Reception is pushed in from the USB
     * recv callback via esp_netif_receive(). */
    const esp_netif_driver_ifconfig_t ifcfg = {
        .handle = (void *)1,             /* non-NULL sentinel: no driver struct  */
        .transmit = netif_transmit,
        .driver_free_rx_buffer = netif_free_rx,
    };
    if (esp_netif_set_driver_config(s_netif, &ifcfg) != ESP_OK) {
        ESP_LOGE(TAG, "esp_netif_set_driver_config failed");
        esp_netif_destroy(s_netif); s_netif = NULL; return;
    }

    s_inited = true;
    ESP_LOGI(TAG, "USB network gadget present but DOWN (arm to bring up)");
}

bool usb_net_activate(void)
{
    if (!s_inited || !s_netif || s_active) return false;
    esp_netif_action_start(s_netif, NULL, 0, NULL);
    esp_netif_action_connected(s_netif, NULL, 0, NULL);   /* link up -> DHCP serves */
    s_active = true;
    ESP_LOGW(TAG, "USB network gadget ARMED: %s/24, DHCP serving", DOLOS_NET_GW);
    return true;
}

void usb_net_deactivate(void)
{
    if (!s_inited || !s_netif || !s_active) return;
    esp_netif_action_disconnected(s_netif, NULL, 0, NULL);
    esp_netif_action_stop(s_netif, NULL, 0, NULL);
    s_active = false;
    ESP_LOGW(TAG, "USB network gadget DISARMED");
}

bool usb_net_is_active(void) { return s_active; }
bool usb_net_available(void) { return true; }
const char *usb_net_gateway_ip(void) { return DOLOS_NET_GW; }

#else  /* NCM not compiled in: inert stubs */

void usb_net_init(void) {}
bool usb_net_activate(void) { return false; }
void usb_net_deactivate(void) {}
bool usb_net_is_active(void) { return false; }
bool usb_net_available(void) { return false; }
const char *usb_net_gateway_ip(void) { return DOLOS_NET_GW; }

#endif
