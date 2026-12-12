// SPDX-License-Identifier: MIT
/* Host test of the vendored receiver core (components/pad_rx) for the cases
 * Wake Rider relies on. The full suite lives with the receiver in
 * virtual-joystick-idea; tests/run_tests.py builds and runs this one. */
#include <stdio.h>
#include "../components/app_pad/include/pad_packet.h"
#include "../components/pad_rx/private/pad_rx_core.h"

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); return 1; } } while (0)
#define MS 1000

static const uint8_t JOY_A[PAD_RX_MAC_LEN] = {0x02, 0, 0, 0, 0, 0x01};
static const uint8_t JOY_B[PAD_RX_MAC_LEN] = {0x02, 0, 0, 0, 0, 0x02};
static const uint8_t JOY_C[PAD_RX_MAC_LEN] = {0x02, 0, 0, 0, 0, 0x03};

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
    pad_rx_core_t c;
    pad_rx_core_init(&c);
    pad_rx_slot_t s[PAD_RX_MAX_SLOTS];
    int64_t t = 1000 * MS;

    /* Joining is closed during play: nobody joins. */
    CHECK(!offer(&c, JOY_A, 1, 0, 0, t));
    CHECK(!offer(&c, JOY_A, 2, 0, PAD_RX_BUTTON_A, t + 30 * MS));
    pad_rx_core_read(&c, t + 30 * MS, s);
    CHECK(s[0].status == PAD_RX_SLOT_EMPTY);

    /* Title screen: a fresh A press joins as P1 and is consumed, so it can't
     * also start a run. The next press is reported. */
    t += 100 * MS;
    pad_rx_core_set_join_open(&c, true, t);
    CHECK(!offer(&c, JOY_A, 3, 0, 0, t));
    CHECK(offer(&c, JOY_A, 4, 0, PAD_RX_BUTTON_A, t + 30 * MS));
    pad_rx_core_read(&c, t + 30 * MS, s);
    CHECK(s[0].status == PAD_RX_SLOT_CONNECTED && s[0].player == 1 && s[0].pressed == 0 && s[0].buttons == 0);
    CHECK(offer(&c, JOY_A, 5, 0, 0, t + 60 * MS));
    CHECK(offer(&c, JOY_A, 6, 0, PAD_RX_BUTTON_A, t + 90 * MS));
    pad_rx_core_read(&c, t + 90 * MS, s);
    CHECK(s[0].pressed == PAD_RX_BUTTON_A);

    /* A second joystick that powers on with A held doesn't join until it
     * releases and presses again; then it is P2. A third one is ignored. */
    t += 200 * MS;
    CHECK(!offer(&c, JOY_B, 1, 0, PAD_RX_BUTTON_A, t));
    CHECK(!offer(&c, JOY_B, 2, 0, 0, t + 30 * MS));
    CHECK(offer(&c, JOY_B, 3, 0, PAD_RX_BUTTON_A, t + 60 * MS));
    CHECK(!offer(&c, JOY_C, 1, 0, 0, t + 60 * MS));
    CHECK(!offer(&c, JOY_C, 2, 0, PAD_RX_BUTTON_A, t + 90 * MS));
    CHECK(pad_rx_core_player_of(&c, JOY_B) == 2 && pad_rx_core_player_of(&c, JOY_C) == 0);

    /* During play P2 goes silent: reconnecting after 250 ms, slot kept, and it
     * comes back as P2 with START still held, which is not a new press. */
    pad_rx_core_set_join_open(&c, false, t + 100 * MS);
    CHECK(offer(&c, JOY_B, 4, 0, PAD_RX_BUTTON_START, t + 100 * MS));
    pad_rx_core_read(&c, t + 100 * MS, s);
    CHECK(s[1].pressed == PAD_RX_BUTTON_START);
    pad_rx_core_read(&c, t + 400 * MS, s);
    CHECK(s[1].status == PAD_RX_SLOT_RESERVED && s[1].x == 0);
    CHECK(offer(&c, JOY_B, 1, 9000, PAD_RX_BUTTON_START, t + 3000 * MS));   /* Rebooted: sequence restarts. */
    pad_rx_core_read(&c, t + 3000 * MS, s);
    CHECK(s[1].status == PAD_RX_SLOT_CONNECTED && s[1].x == 9000 && s[1].pressed == 0);
    printf("ok\n");
    return 0;
}
