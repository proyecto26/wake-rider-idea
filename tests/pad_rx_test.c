// SPDX-License-Identifier: MIT
/* Host test for the receiver state machine (no radio):
 *   mkdir -p build-test && cc -std=c11 -Wall -Wextra -Werror -Icomponents/app_pad_rx/include \
 *      -Icomponents/app_pad_rx tests/pad_rx_test.c components/app_pad_rx/pad_rx_core.c \
 *      components/app_pad_rx/pad_packet.c -o build-test/pad_rx_test && build-test/pad_rx_test */
#include <stdio.h>
#include "pad_packet.h"
#include "private/pad_rx_core.h"

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); return 1; } } while (0)
#define MS 1000

static const uint8_t JOY_A[PAD_RX_MAC_LEN] = {0x1c, 0x29, 0x04, 0xd1, 0x20, 0xb4};
static const uint8_t JOY_B[PAD_RX_MAC_LEN] = {0x1c, 0x29, 0x04, 0xd1, 0x18, 0x3a};

static bool offer(pad_rx_core_t *core, const uint8_t *mac, uint16_t seq, int16_t x, uint16_t buttons, int64_t now)
{
    const pad_packet_state_t state = {.flags = 0x02, .sequence = seq, .x = x, .y = 0, .buttons = buttons, .hat = 0};
    uint8_t packet[PAD_PACKET_SIZE];
    if (pad_packet_encode(&state, packet, sizeof(packet)) != PAD_PACKET_OK) {
        return false;
    }
    return pad_rx_core_receive(core, mac, packet, sizeof(packet), now);
}

int main(void)
{
    pad_rx_core_t c = {0};
    int64_t t = 1000 * MS;
    CHECK(pad_rx_core_read(&c, t).status == PAD_RX_WAITING);

    /* First packet: connected, held buttons of a new controller are presses. */
    CHECK(offer(&c, JOY_A, 100, 16000, PAD_RX_BUTTON_A, t));
    pad_rx_state_t s = pad_rx_core_read(&c, t);
    CHECK(s.status == PAD_RX_CONNECTED && s.x == 16000 && (s.pressed & PAD_RX_BUTTON_A));
    CHECK(pad_rx_core_read(&c, t).pressed == 0);                 /* Reported once. */

    /* Duplicates and late packets are dropped; the next one is accepted. */
    CHECK(!offer(&c, JOY_A, 100, -5, 0, t + 10 * MS));
    CHECK(!offer(&c, JOY_A, 99, -5, 0, t + 20 * MS));
    CHECK(offer(&c, JOY_A, 101, 0, 0, t + 33 * MS));

    /* Press and release between two reads still reports the press. */
    CHECK(offer(&c, JOY_A, 102, 0, PAD_RX_BUTTON_START, t + 66 * MS));
    CHECK(offer(&c, JOY_A, 103, 0, 0, t + 99 * MS));
    s = pad_rx_core_read(&c, t + 100 * MS);
    CHECK((s.pressed & PAD_RX_BUTTON_START) && !(s.buttons & PAD_RX_BUTTON_START));

    /* Sequence wrap 65535 -> 0 is newer, not older. */
    c.sequence = 65535;
    CHECK(offer(&c, JOY_A, 0, 1, 0, t + 133 * MS));
    CHECK(offer(&c, JOY_A, 1, 1, 0, t + 166 * MS));

    /* A second controller is ignored while the first keeps talking. */
    CHECK(!offer(&c, JOY_B, 5, 999, 0, t + 200 * MS));

    /* 250 ms of silence: waiting, no stale input. */
    t += 166 * MS;
    s = pad_rx_core_read(&c, t + 260 * MS);
    CHECK(s.status == PAD_RX_WAITING && s.x == 0 && s.buttons == 0);

    /* Same controller restarted (sequence back to 0) is accepted after 500 ms. */
    CHECK(!offer(&c, JOY_A, 0, 7, 0, t + 400 * MS));             /* Too soon: looks like a replay. */
    CHECK(offer(&c, JOY_A, 0, 7, 0, t + 600 * MS));
    CHECK(pad_rx_core_read(&c, t + 600 * MS).x == 7);

    /* Reconnecting with START still held is not a new press. */
    CHECK(offer(&c, JOY_A, 1, 7, PAD_RX_BUTTON_START, t + 633 * MS));
    (void)pad_rx_core_read(&c, t + 633 * MS);
    CHECK(offer(&c, JOY_A, 2, 7, PAD_RX_BUTTON_START, t + 1200 * MS));
    CHECK(pad_rx_core_read(&c, t + 1200 * MS).pressed == 0);

    /* After 3 s of silence another controller may take over. */
    CHECK(!offer(&c, JOY_B, 9, 3, 0, t + 3000 * MS));
    CHECK(offer(&c, JOY_B, 9, 3, PAD_RX_BUTTON_A, t + 4300 * MS));
    s = pad_rx_core_read(&c, t + 4300 * MS);
    CHECK(s.x == 3 && (s.pressed & PAD_RX_BUTTON_A));

    /* Corrupt datagrams never count. */
    const uint8_t junk[PAD_PACKET_SIZE] = {0x56, 0x4A, 0x01};
    CHECK(!pad_rx_core_receive(&c, JOY_B, junk, sizeof(junk), t + 4400 * MS));

    printf("ok\n");
    return 0;
}
