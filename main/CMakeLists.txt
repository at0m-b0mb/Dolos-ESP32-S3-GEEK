idf_component_register(
    SRCS "dolos_main.c" "display.c" "usb_hid.c" "usb_msc.c" "payload.c"
         "net_wifi.c" "console_server.c" "console_tls.c" "usb_net.c" "payload_crypt.c"
    INCLUDE_DIRS "."
    REQUIRES ducky ui dconsole esp_tinyusb fatfs sdmmc esp_driver_sdspi
             esp_lcd driver esp_driver_gpio esp_driver_spi nvs_flash esp_timer
             esp_wifi esp_netif esp_eth esp_event esp_http_server esp_https_server
             mbedtls esp_hw_support
    EMBED_TXTFILES "console.html"
)
