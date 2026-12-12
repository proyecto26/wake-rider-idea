# Firmware: ESP-NOW glue, the platform-free receiver core and the vendored
# packet decoder. The Host simulator compiles pad_rx_host.c instead, through
# game.sim.json; tests/pad_rx_test.c exercises the core on the Host.
idf_component_register(SRCS "pad_rx_espnow.c" "pad_rx_core.c" "pad_packet.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "private"
    PRIV_REQUIRES esp_wifi esp_netif esp_event nvs_flash esp_timer log)
