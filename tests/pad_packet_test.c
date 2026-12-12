// SPDX-License-Identifier: MIT
/* Host test for the vendored Virtual Joystick decoder:
 *   mkdir -p build-test && cc -std=c11 -Wall -Wextra -Werror -Icomponents/app_pad_rx/include \
 *      tests/pad_packet_test.c components/app_pad_rx/pad_packet.c -o build-test/pad_packet_test \
 *      && build-test/pad_packet_test */
#include <stdio.h>
#include <string.h>
#include "pad_packet.h"

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); return 1; } } while (0)

int main(void)
{
    /* Example from the Virtual Joystick README: stick active, sequence 0x0102,
     * x = +0.5, y = full down, A and START held, hat E. */
    static const uint8_t example[PAD_PACKET_SIZE] = {
        0x56, 0x4A, 0x01, 0x02, 0x02, 0x01, 0x00, 0x40, 0x01, 0x80, 0x21, 0x00, 0x03, 0x00, 0x53, 0xAC,
    };
    pad_packet_state_t pad;
    CHECK(pad_packet_decode(example, sizeof(example), &pad) == PAD_PACKET_OK);
    CHECK(pad.sequence == 0x0102 && pad.x == 0x4000 && pad.y == -32767);
    CHECK(pad.buttons == 0x0021);   /* A (bit 0) and START (bit 5). */

    uint8_t bad[PAD_PACKET_SIZE];
    memcpy(bad, example, sizeof(bad));
    bad[7] ^= 0x01;                 /* Corrupt x: CRC must reject it. */
    CHECK(pad_packet_decode(bad, sizeof(bad), &pad) == PAD_PACKET_ERR_CRC);
    CHECK(pad_packet_decode(example, sizeof(example) - 1, &pad) == PAD_PACKET_ERR_SIZE);
    memcpy(bad, example, sizeof(bad));
    bad[2] = 2;                     /* Future version: rejected, not misread. */
    CHECK(pad_packet_decode(bad, sizeof(bad), &pad) != PAD_PACKET_OK);
    printf("ok\n");
    return 0;
}
