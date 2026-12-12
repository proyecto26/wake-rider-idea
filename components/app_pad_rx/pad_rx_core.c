// SPDX-License-Identifier: MIT
/* Which datagrams to trust and how to report them; see private/pad_rx_core.h. */
#include <string.h>
#include "include/pad_packet.h"
#include "private/pad_rx_core.h"

bool pad_rx_core_receive(pad_rx_core_t *core, const uint8_t mac[PAD_RX_MAC_LEN],
                         const uint8_t *data, size_t length, int64_t now_us)
{
    pad_packet_state_t pad;
    if (!core || !mac || !data || pad_packet_decode(data, length, &pad) != PAD_PACKET_OK) {
        return false;
    }
    const int64_t silence = now_us - core->last_us;
    const bool same = core->have_sender && memcmp(core->sender, mac, PAD_RX_MAC_LEN) == 0;
    if (core->have_sender && !same && silence < PAD_RX_SWITCH_US) {
        return false;                                /* Follow one controller at a time. */
    }
    if (same && silence < PAD_RX_RESYNC_US && (int16_t)(pad.sequence - core->sequence) <= 0) {
        return false;                                /* Duplicate or late packet (wrap-safe). */
    }
    if (!same) {
        memcpy(core->sender, mac, PAD_RX_MAC_LEN);
        core->have_sender = true;
        core->buttons = 0;                           /* A new controller's held buttons are presses. */
    }
    core->pressed |= (uint16_t)(pad.buttons & ~core->buttons);
    core->buttons = pad.buttons;
    core->x = pad.x;
    core->y = pad.y;
    core->sequence = pad.sequence;
    core->last_us = now_us;
    return true;
}

pad_rx_state_t pad_rx_core_read(pad_rx_core_t *core, int64_t now_us)
{
    pad_rx_state_t out = {.status = PAD_RX_WAITING};
    if (!core) {
        return out;
    }
    if (core->have_sender && now_us - core->last_us < PAD_RX_CONNECTED_US) {
        out.status = PAD_RX_CONNECTED;
        out.x = core->x;
        out.y = core->y;
        out.buttons = core->buttons;
        out.pressed = core->pressed;
    }
    core->pressed = 0;
    return out;
}

void pad_rx_core_clear_presses(pad_rx_core_t *core)
{
    if (core) {
        core->pressed = 0;
    }
}
