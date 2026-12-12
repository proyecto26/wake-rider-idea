// SPDX-License-Identifier: MIT
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Receiver for Virtual Joystick packets. Process-wide singleton: call from
 * the game loop only. Contracts: ../README.md. */
typedef enum {
    PAD_RX_OFF = 0,       /**< Not listening. */
    PAD_RX_STARTING,      /**< Radio start requested, not ready yet. */
    PAD_RX_WAITING,       /**< Listening, no controller heard recently. */
    PAD_RX_CONNECTED,     /**< A controller's packets are arriving. */
    PAD_RX_NO_RADIO,      /**< The radio failed to start. */
} pad_rx_status_t;

typedef struct {
    pad_rx_status_t status;
    int16_t x;            /**< -32767..32767, right positive. */
    int16_t y;            /**< -32767..32767, up positive. */
    uint16_t buttons;     /**< Held: bit 0 A, 1 B, 2 X, 3 Y, 4 SELECT, 5 START. */
    uint16_t pressed;     /**< Buttons that went down since the previous read. */
} pad_rx_state_t;

#define PAD_RX_BUTTON_A      0x0001U
#define PAD_RX_BUTTON_START  0x0020U

/** Start (once) or stop listening. Starting never blocks: the radio comes up
 * in a background task. Stopping only ignores packets; the radio stays up. */
void pad_rx_set_enabled(bool enabled);
/** Latest controller state; status WAITING after about 250 ms of silence.
 * Reading clears `pressed`, so each press is reported exactly once. */
pad_rx_state_t pad_rx_read(void);

#ifdef __cplusplus
}
#endif
