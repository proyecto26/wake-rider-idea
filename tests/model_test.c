// SPDX-License-Identifier: MIT
/* Host test for the Wake Rider rules, no Engine or display needed:
 *   mkdir -p build-test && cc -std=c11 -Wall -Wextra -Werror -Icomponents/app_game/include \
 *      tests/model_test.c components/app_game/app_game.c -lm -o build-test/model_test && build-test/model_test */
#include <math.h>
#include <stdio.h>
#include "app_game.h"

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); return 1; } } while (0)

static const app_game_config_t CONFIG = {480, 480, 30, 0x57414B45U};

static void tap(app_game_handle_t g, int32_t x, int32_t y)
{
    app_game_set_pointer(g, x, y, true);
    app_game_set_pointer(g, x, y, false);
}

/* Run ticks until the phase changes away from `phase` or the budget ends. */
static void run_while(app_game_handle_t g, app_game_phase_t phase, int ticks)
{
    for (int i = 0; i < ticks && app_game_world(g)->phase == phase; ++i) {
        app_game_update(g);
    }
}

static int test_run_to_game_over(void)
{
    app_game_handle_t g = NULL;
    CHECK(app_game_create(&CONFIG, &g) == APP_GAME_OK);
    const app_game_world_t *w = app_game_world(g);
    CHECK(w->phase == APP_GAME_PHASE_MENU && w->lives == 3);
    tap(g, 240, 420);                                   /* Below the title's toggles. */
    CHECK(w->phase == APP_GAME_PHASE_INTRO);
    run_while(g, APP_GAME_PHASE_INTRO, 30 * 5);
    CHECK(w->phase == APP_GAME_PHASE_PLAY && w->skier_visible);
    /* Nobody steers: aimed hazards keep coming until the last life is lost. */
    for (int i = 0; i < 30 * 600 && w->phase != APP_GAME_PHASE_OVER; ++i) {
        app_game_update(g);
    }
    CHECK(w->phase == APP_GAME_PHASE_OVER && w->lives == 0);
    CHECK(w->best > 0 && w->best >= w->score);
    tap(g, 240, 420);
    CHECK(w->phase == APP_GAME_PHASE_INTRO && w->lives == 3);
    app_game_destroy(&g);
    return 0;
}

static app_game_pad_t pad(app_game_pad_status_t status, float x, float y, bool a, bool start)
{
    return (app_game_pad_t) {status, x, y, a, start, false, false};
}

static int test_joystick(void)
{
    app_game_handle_t g = NULL;
    CHECK(app_game_create(&CONFIG, &g) == APP_GAME_OK);
    const app_game_world_t *w = app_game_world(g);
    CHECK(!w->pad_enabled);
    app_game_pad_t p = pad(APP_GAME_PAD_CONNECTED, 0.0f, 0.0f, true, false);
    app_game_set_pad(g, &p);
    CHECK(w->phase == APP_GAME_PHASE_MENU);            /* PAD off: ignored. */

    /* The title's PAD toggle turns it on; A starts a run on press. */
    tap(g, APP_GAME_PAD_BUTTON_X + 10, APP_GAME_TILT_BUTTON_Y + 10);
    CHECK(w->pad_enabled && w->phase == APP_GAME_PHASE_MENU);
    app_game_set_pad(g, &p);
    CHECK(w->phase == APP_GAME_PHASE_INTRO && w->pad_status == APP_GAME_PAD_CONNECTED);
    run_while(g, APP_GAME_PHASE_INTRO, 30 * 5);
    CHECK(w->phase == APP_GAME_PHASE_PLAY);

    /* Stick right and up: the boat moves right and up the screen, beating tilt. */
    app_game_set_tilt(g, 0.45f, 0.45f);
    const float x0 = w->boat.x, y0 = w->boat.y;
    p = pad(APP_GAME_PAD_CONNECTED, 1.0f, 1.0f, true, false);
    for (int i = 0; i < 10; ++i) {
        app_game_set_pad(g, &p);
        app_game_update(g);
    }
    CHECK(w->boat.x > x0 + 20.0f && w->boat.y < y0 - 20.0f);

    /* Stick down moves the boat down the screen. */
    const float y1 = w->boat.y;
    p = pad(APP_GAME_PAD_CONNECTED, 0.0f, -1.0f, true, false);
    for (int i = 0; i < 15; ++i) {
        app_game_set_pad(g, &p);
        app_game_update(g);
    }
    CHECK(w->boat.y > y1 + 20.0f);

    /* A finger beats the stick. */
    p = pad(APP_GAME_PAD_CONNECTED, 1.0f, 0.0f, false, false);
    for (int i = 0; i < 40; ++i) {
        app_game_set_pointer(g, 150, 300, true);
        app_game_set_pad(g, &p);
        app_game_update(g);
    }
    CHECK(w->boat.x < 200.0f);
    app_game_set_pointer(g, 150, 300, false);

    /* START pauses on press; holding it changes nothing; pressing again resumes. */
    p = pad(APP_GAME_PAD_CONNECTED, 0.0f, 0.0f, false, true);
    app_game_set_pad(g, &p);
    CHECK(w->paused);
    app_game_set_pad(g, &p);
    CHECK(w->paused);
    p.start = false;
    app_game_set_pad(g, &p);
    p.start = true;
    app_game_set_pad(g, &p);
    CHECK(!w->paused);

    /* A START press that came and went between two samples still pauses, once;
     * an A press in the same way resumes. */
    p = pad(APP_GAME_PAD_CONNECTED, 0.0f, 0.0f, false, false);
    p.start_pressed = true;
    app_game_set_pad(g, &p);
    CHECK(w->paused);
    p.start_pressed = false;
    app_game_set_pad(g, &p);
    CHECK(w->paused);
    p.a_pressed = true;
    app_game_set_pad(g, &p);
    CHECK(!w->paused);

    /* Silence: the stick no longer steers and tilt takes over again. */
    app_game_set_tilt(g, 0.45f, 0.9f);                 /* Resume re-levelled at (0.45, 0.45). */
    const float y2 = w->boat.y;
    p = pad(APP_GAME_PAD_WAITING, 0.0f, 1.0f, false, false);
    for (int i = 0; i < 15; ++i) {
        app_game_set_pad(g, &p);
        app_game_update(g);
    }
    CHECK(w->pad_status == APP_GAME_PAD_WAITING);
    CHECK(w->boat.y > y2 + 10.0f);                     /* Tilt toward the player moves down. */

    /* The pause menu's PAD entry turns it off. */
    tap(g, APP_GAME_PAUSE_BUTTON_X + 10, APP_GAME_PAUSE_BUTTON_Y + 10);
    CHECK(w->paused);
    app_game_set_pointer(g, 240, APP_GAME_MENU_PAD_Y + 10, true);
    CHECK(!w->pad_enabled && w->pad_status == APP_GAME_PAD_OFF);
    app_game_destroy(&g);
    return 0;
}

int main(void)
{
    if (test_run_to_game_over() || test_joystick()) {
        return 1;
    }
    printf("ok\n");
    return 0;
}
