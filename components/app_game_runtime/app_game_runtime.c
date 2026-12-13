// SPDX-License-Identifier: Apache-2.0
#include <stdio.h>
#include "include/app_game_runtime.h"
/* Engine Host accepts source lists, not component include paths. Reference only
 * the model's public header so these translation units work on both targets. */
#include "../app_game/include/app_game.h"
#include "../pad_rx/include/pad_rx.h"
#include "private/game_config.h"
#include "private/game_view.h"
#include "raylib_lite_raylib.h"

typedef struct {
    app_game_handle_t game;
    uint8_t channel;        /* Last CH setting handed to the receiver; 0 before the first. */
} host_state_t;

static int initialize(void *value, const char *asset_root)
{
    (void)asset_root;
    host_state_t *state = value;
    const app_game_config_t config = {GAME_WIDTH, GAME_HEIGHT, GAME_TICK_HZ, GAME_SEED};
    if (app_game_create(&config, &state->game) != APP_GAME_OK) {
        return -1;
    }
    InitWindow(GAME_WIDTH, GAME_HEIGHT, GAME_TITLE);
    SetTargetFPS(GAME_TICK_HZ);
    return 0;
}

static void shutdown(void *value)
{
    host_state_t *state = value;
    app_game_destroy(&state->game);
}

static void input(void *value, const raylib_lite_game_input_v1_t *event)
{
    host_state_t *state = value;
    if (!event) {
        return;
    }
    /* Single-touch game: any track steers; the latest event wins. */
    if (event->type == RAYLIB_LITE_GAME_INPUT_POINTER) {
        app_game_set_pointer(state->game, event->x, event->y, event->pressed);
    } else if (event->type == RAYLIB_LITE_GAME_INPUT_IMU) {
        app_game_set_tilt(state->game, event->value_x, event->value_y);
    } else if (event->type == RAYLIB_LITE_GAME_INPUT_CONTROL) {
        switch (event->code) {
        case RAYLIB_LITE_GAME_CONTROL_PAUSE: app_game_set_paused(state->game, true); break;
        case RAYLIB_LITE_GAME_CONTROL_RESUME: app_game_set_paused(state->game, false); break;
        case RAYLIB_LITE_GAME_CONTROL_RESET: app_game_reset(state->game); break;
        default: break;
        }
    } else if (event->type == RAYLIB_LITE_GAME_INPUT_ACTION && event->pressed) {
        if (event->code == GAME_ACTION_RESET) {
            app_game_reset(state->game);
        }
        if (event->code == GAME_ACTION_PAUSE) {
            const app_game_world_t *world = app_game_world(state->game);
            app_game_set_paused(state->game, world && !world->paused);
        }
    }
}

static app_game_pad_status_t radio_status(pad_rx_radio_t radio)
{
    switch (radio) {
    case PAD_RX_STARTING: return APP_GAME_PAD_STARTING;
    case PAD_RX_WAITING: return APP_GAME_PAD_WAITING;
    case PAD_RX_NO_RADIO: return APP_GAME_PAD_NO_RADIO;
    case PAD_RX_OFF:
    default: return APP_GAME_PAD_OFF;
    }
}

static app_game_slot_status_t slot_status(pad_rx_slot_status_t status)
{
    switch (status) {
    case PAD_RX_SLOT_CONNECTED: return APP_GAME_SLOT_CONNECTED;
    case PAD_RX_SLOT_RESERVED: return APP_GAME_SLOT_RECONNECTING;
    case PAD_RX_SLOT_EMPTY:
    default: return APP_GAME_SLOT_EMPTY;
    }
}

/* Follow the PAD and CH settings (the channel only when it changes), open
 * joining on the title, pause and game over cards, and pass every slot to the
 * model once per tick (also while paused, so START can resume and the receiver
 * reports each press once). */
static void sync_pads(host_state_t *state)
{
    app_game_handle_t game = state->game;
    const app_game_world_t *world = app_game_world(game);
    if (!world) {
        return;
    }
    if (world->channel != state->channel) {
        pad_rx_set_channel(world->channel);
        state->channel = world->channel;
    }
    pad_rx_set_enabled(world->pad_enabled);
    pad_rx_set_join_open(app_game_join_open(world));
    pad_rx_slot_t rx[PAD_RX_MAX_SLOTS];
    app_game_pads_t pads = {.radio = radio_status(pad_rx_read_slots(rx))};
    for (int i = 0; i < APP_GAME_PLAYERS && i < PAD_RX_MAX_SLOTS; ++i) {
        pads.slot[i] = (app_game_pad_t) {
            .status = slot_status(rx[i].status),
            .x = (float)rx[i].x / 32767.0f,
            .y = (float)rx[i].y / 32767.0f,
            .a_pressed = (rx[i].pressed & PAD_RX_BUTTON_A) != 0U,
            .start_pressed = (rx[i].pressed & PAD_RX_BUTTON_START) != 0U,
        };
    }
    app_game_set_pads(game, &pads);
}

static void update(void *value)
{
    host_state_t *state = value;
    sync_pads(state);
    app_game_update(state->game);
}

static int render(void *value)
{
    const app_game_world_t *world = app_game_world(((host_state_t *)value)->game);
    if (!world) {
        return -1;
    }
    BeginDrawing();
    if (!raylib_lite_raylib_frame_available()) {
        EndDrawing();
        return -1;
    }
    ClearBackground(BLACK);
    game_view_draw(world, GAME_WIDTH, GAME_HEIGHT);
    EndDrawing();
    return 0;
}

static const char *phase_name(app_game_phase_t phase)
{
    static const char *const names[] = {"menu", "intro", "play", "crash", "over"};
    return (unsigned)phase < sizeof(names) / sizeof(names[0]) ? names[phase] : "unknown";
}

static const char *slot_name(app_game_slot_status_t status)
{
    static const char *const names[] = {"empty", "connected", "reconnecting"};
    return (unsigned)status < sizeof(names) / sizeof(names[0]) ? names[status] : "unknown";
}

static uint32_t state_hash(const void *value)
{
    const app_game_world_t *w = app_game_world(((const host_state_t *)value)->game);
    if (!w) {
        return 0;
    }
    /* Hash named fields, avoiding platform-dependent struct padding. */
    uint32_t hash = w->tick;
    hash = hash * 31U + (uint32_t)w->phase;
    hash = hash * 31U + w->score;
    hash = hash * 31U + w->lives;
    hash = hash * 31U + (uint32_t)(int32_t)w->boat.x;
    hash = hash * 31U + (uint32_t)(int32_t)w->boat.y;
    hash = hash * 31U + (uint32_t)(int32_t)w->skier.y;
    for (int i = 0; i < APP_GAME_MAX_ITEMS; ++i) {
        hash = hash * 31U + (w->items[i].alive ? (uint32_t)(int32_t)w->items[i].pos.x : 0U);
    }
    hash = hash * 31U + w->tilt_enabled;
    hash = hash * 31U + w->pad_enabled;
    return hash * 31U + w->paused;
}

static int state_json(const void *value, char *output, size_t capacity)
{
    if (!output || !capacity) {
        return -1;
    }
    const app_game_world_t *w = app_game_world(((const host_state_t *)value)->game);
    if (!w) {
        return -1;
    }
    int items = 0;
    for (int i = 0; i < APP_GAME_MAX_ITEMS; ++i) {
        items += w->items[i].alive ? 1 : 0;
    }
    int size = snprintf(output, capacity,
                        "{\"phase\":\"%s\",\"paused\":%s,\"tick\":%lu,\"score\":%lu,"
                        "\"best\":%lu,\"lives\":%u,\"tilt\":%s,\"pad\":%s,\"channel\":%u,\"pad_status\":%d,\"p1\":\"%s\",\"p2\":\"%s\",\"items\":%d,\"skier_visible\":%s,"
                        "\"hopping\":%s,\"hop_ready\":%s,\"hops_cleared\":%lu,\"steer_player\":%u,\"hop_player\":%u,"
                        "\"boat_x\":%d,\"boat_y\":%d,\"skier_x\":%d,\"skier_y\":%d,"
                        "\"state_hash\":\"%08lx\"}",
                        phase_name(w->phase), w->paused ? "true" : "false",
                        (unsigned long)w->tick, (unsigned long)w->score, (unsigned long)w->best,
                        (unsigned)w->lives, w->tilt_enabled ? "true" : "false",
                        w->pad_enabled ? "true" : "false", (unsigned)w->channel, (int)w->pad_status,
                        slot_name(w->pad_slot[0]), slot_name(w->pad_slot[1]), items, w->skier_visible ? "true" : "false",
                        w->hopping ? "true" : "false", !w->hopping && w->hop_cooldown <= 0.0f ? "true" : "false",
                        (unsigned long)w->hops_cleared, (unsigned)w->steer_player, (unsigned)w->hop_player,
                        (int)w->boat.x, (int)w->boat.y, (int)w->skier.x, (int)w->skier.y,
                        (unsigned long)state_hash(value));
    return size < 0 || (size_t)size >= capacity ? -1 : size;
}

static const raylib_lite_game_module_v1_t s_module = {
    .descriptor = {
        RAYLIB_LITE_GAME_MODULE_ABI_V1, GAME_NAME, GAME_TITLE,
        GAME_WIDTH, GAME_HEIGHT, GAME_TICK_HZ, 1
    },
    .state_size = sizeof(host_state_t),
    .initialize = initialize, .shutdown = shutdown, .input = input,
    .update = update, .render = render,
    .state_hash = state_hash, .state_json = state_json,
};

const raylib_lite_game_module_v1_t *app_game_runtime_module(void)
{
    return &s_module;
}
