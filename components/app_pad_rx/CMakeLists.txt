# Firmware: ESP-NOW receiver plus the vendored packet decoder. The Host
# simulator compiles pad_rx_host.c instead, through game.sim.json.
idf_component_register(SRCS "pad_rx_espnow.c" "pad_packet.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_wifi esp_netif esp_event nvs_flash esp_timer log)
