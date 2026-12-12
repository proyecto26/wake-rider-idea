// SPDX-License-Identifier: MIT
/* Host simulator stand-in: there is no radio, so an enabled receiver waits
 * forever. Controller mapping is covered by tests/model_test.c. */
#include "include/pad_rx.h"

static bool s_enabled;

void pad_rx_set_enabled(bool enabled)
{
    s_enabled = enabled;
}

pad_rx_state_t pad_rx_read(void)
{
    return (pad_rx_state_t) {
        .status = s_enabled ? PAD_RX_WAITING : PAD_RX_OFF,
    };
}
