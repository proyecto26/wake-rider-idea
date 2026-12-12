# Layer note: the firmware ESP-NOW receiver replaces this stand-in later; the
# Host simulator always compiles pad_rx_host.c through game.sim.json.
idf_component_register(SRCS "pad_rx_host.c" INCLUDE_DIRS "include")
