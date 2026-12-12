// SPDX-License-Identifier: MIT
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "../include/pad_rx.h"

/* Platform-free receiver state machine, shared by the ESP-NOW glue and the
 * Host unit tests. Not thread-safe: the caller serializes every call. */
#define PAD_RX_MAC_LEN        6
#define PAD_RX_CONNECTED_US   250000   /* Younger packets mean "connected". */
#define PAD_RX_RESYNC_US      500000   /* After this silence any sequence is accepted. */
#define PAD_RX_SWITCH_US      3000000  /* Another controller may take over after this. */

typedef struct {
    bool have_sender;
    uint8_t sender[PAD_RX_MAC_LEN];
    uint16_t sequence;
    int64_t last_us;
    int16_t x, y;
    uint16_t buttons;
    uint16_t pressed;
} pad_rx_core_t;

/** Offer one received datagram. Returns true when it was accepted. */
bool pad_rx_core_receive(pad_rx_core_t *core, const uint8_t mac[PAD_RX_MAC_LEN],
                         const uint8_t *data, size_t length, int64_t now_us);
/** CONNECTED or WAITING sample; clears the pending presses. */
pad_rx_state_t pad_rx_core_read(pad_rx_core_t *core, int64_t now_us);
/** Drop pending presses (used when the PAD setting turns off). */
void pad_rx_core_clear_presses(pad_rx_core_t *core);
