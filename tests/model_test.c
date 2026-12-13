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

/* Only P1 joined: one connected slot with this stick and these presses. */
static app_game_pads_t solo(app_game_slot_status_t status, float x, float y, bool a_pressed, bool start_pressed)
{
    app_game_pads_t p = {.radio = APP_GAME_PAD_WAITING};
    p.slot[0] = (app_game_pad_t) {status, x, y, a_pressed, start_pressed};
    return p;
}

static int test_joystick(void)
{
    app_game_handle_t g = NULL;
    CHECK(app_game_create(&CONFIG, &g) == APP_GAME_OK);
    const app_game_world_t *w = app_game_world(g);
    CHECK(!w->pad_enabled);
    CHECK(app_game_join_open(w));
    app_game_pads_t p = solo(APP_GAME_SLOT_CONNECTED, 0.0f, 0.0f, true, false);
    app_game_set_pads(g, &p);
    CHECK(w->phase == APP_GAME_PHASE_MENU);            /* PAD off: ignored. */

    /* The title's PAD toggle turns it on; A starts a run on press. */
    tap(g, APP_GAME_PAD_BUTTON_X + 10, APP_GAME_TILT_BUTTON_Y + 10);
    CHECK(w->pad_enabled && w->phase == APP_GAME_PHASE_MENU);
    app_game_set_pads(g, &p);
    CHECK(w->phase == APP_GAME_PHASE_INTRO && w->pad_status == APP_GAME_PAD_WAITING);
    CHECK(w->pad_slot[0] == APP_GAME_SLOT_CONNECTED && w->pad_slot[1] == APP_GAME_SLOT_EMPTY);
    CHECK(!app_game_join_open(w));                     /* Joining closes during a run. */
    run_while(g, APP_GAME_PHASE_INTRO, 30 * 5);
    CHECK(w->phase == APP_GAME_PHASE_PLAY);

    /* Stick right and up: the boat moves right and up the screen, beating tilt. */
    app_game_set_tilt(g, 0.45f, 0.45f);
    const float x0 = w->boat.x, y0 = w->boat.y;
    p = solo(APP_GAME_SLOT_CONNECTED, 1.0f, 1.0f, false, false);
    for (int i = 0; i < 10; ++i) {
        app_game_set_pads(g, &p);
        app_game_update(g);
    }
    CHECK(w->boat.x > x0 + 20.0f && w->boat.y < y0 - 20.0f);

    /* Stick down moves the boat down the screen. */
    const float y1 = w->boat.y;
    p = solo(APP_GAME_SLOT_CONNECTED, 0.0f, -1.0f, false, false);
    for (int i = 0; i < 15; ++i) {
        app_game_set_pads(g, &p);
        app_game_update(g);
    }
    CHECK(w->boat.y > y1 + 20.0f);

    /* A finger beats the stick. */
    p = solo(APP_GAME_SLOT_CONNECTED, 1.0f, 0.0f, false, false);
    for (int i = 0; i < 40; ++i) {
        app_game_set_pointer(g, 150, 300, true);
        app_game_set_pads(g, &p);
        app_game_update(g);
    }
    CHECK(w->boat.x < 200.0f);
    app_game_set_pointer(g, 150, 300, false);

    /* START pauses on press; a tick without a press changes nothing; the next press resumes. */
    p = solo(APP_GAME_SLOT_CONNECTED, 0.0f, 0.0f, false, true);
    app_game_set_pads(g, &p);
    CHECK(w->paused && app_game_join_open(w));
    const app_game_pads_t idle = solo(APP_GAME_SLOT_CONNECTED, 0.0f, 0.0f, false, false);
    app_game_set_pads(g, &idle);
    CHECK(w->paused);
    app_game_set_pads(g, &p);
    CHECK(!w->paused);

    /* An A press resumes from pause too. */
    app_game_set_pads(g, &p);
    CHECK(w->paused);
    p = solo(APP_GAME_SLOT_CONNECTED, 0.0f, 0.0f, true, false);
    app_game_set_pads(g, &p);
    CHECK(!w->paused);

    /* Silence: the stick no longer steers and tilt takes over again. */
    app_game_set_tilt(g, 0.45f, 0.9f);                 /* Resume re-levelled at (0.45, 0.45). */
    const float y2 = w->boat.y;
    p = solo(APP_GAME_SLOT_RECONNECTING, 0.0f, 0.0f, false, false);
    for (int i = 0; i < 15; ++i) {
        app_game_set_pads(g, &p);
        app_game_update(g);
    }
    CHECK(w->pad_slot[0] == APP_GAME_SLOT_RECONNECTING);
    CHECK(w->boat.y > y2 + 10.0f);                     /* Tilt toward the player moves down. */

    /* The pause menu's PAD entry turns it off. */
    tap(g, APP_GAME_PAUSE_BUTTON_X + 10, APP_GAME_PAUSE_BUTTON_Y + 10);
    CHECK(w->paused);
    app_game_set_pointer(g, 240, APP_GAME_MENU_PAD_Y + 10, true);
    CHECK(!w->pad_enabled && w->pad_status == APP_GAME_PAD_OFF && w->pad_slot[0] == APP_GAME_SLOT_EMPTY);
    app_game_destroy(&g);
    return 0;
}

static app_game_pads_t start_press(void)
{
    return solo(APP_GAME_SLOT_CONNECTED, 0.0f, 0.0f, false, true);
}

/* START pauses during the intro; the boat and the tick freeze, and resuming
 * finishes the intro into play. */
static int test_pause_during_intro(void)
{
    app_game_handle_t g = NULL;
    CHECK(app_game_create(&CONFIG, &g) == APP_GAME_OK);
    const app_game_world_t *w = app_game_world(g);
    app_game_set_pad_enabled(g, true);
    tap(g, 240, 420);
    for (int i = 0; i < 10; ++i) {
        app_game_update(g);
    }
    CHECK(w->phase == APP_GAME_PHASE_INTRO);
    const app_game_pads_t p = start_press();
    app_game_set_pads(g, &p);
    CHECK(w->paused);
    const uint32_t tick = w->tick;
    const float x = w->boat.x;
    for (int i = 0; i < 30 * 5; ++i) {
        app_game_update(g);                            /* Five paused seconds. */
    }
    CHECK(w->tick == tick && w->phase == APP_GAME_PHASE_INTRO && w->boat.x == x);
    app_game_set_pads(g, &p);                           /* START again resumes. */
    CHECK(!w->paused);
    run_while(g, APP_GAME_PHASE_INTRO, 30 * 5);
    CHECK(w->phase == APP_GAME_PHASE_PLAY);
    app_game_destroy(&g);
    return 0;
}

/* START pauses during a crash; the boat speeding off and the tick freeze, and
 * resuming lets the boat leave and tow the skier back in. */
static int test_pause_during_crash(void)
{
    app_game_handle_t g = NULL;
    CHECK(app_game_create(&CONFIG, &g) == APP_GAME_OK);
    const app_game_world_t *w = app_game_world(g);
    app_game_set_pad_enabled(g, true);
    tap(g, 240, 420);
    for (int i = 0; i < 30 * 300 && w->phase != APP_GAME_PHASE_CRASH; ++i) {
        app_game_update(g);                            /* Nobody steers: an aimed hazard hits. */
    }
    CHECK(w->phase == APP_GAME_PHASE_CRASH && w->lives == 2);
    const app_game_pads_t p = start_press();
    app_game_set_pads(g, &p);
    CHECK(w->paused);
    const uint32_t tick = w->tick;
    const float x = w->boat.x;
    for (int i = 0; i < 30 * 5; ++i) {
        app_game_update(g);
    }
    CHECK(w->tick == tick && w->phase == APP_GAME_PHASE_CRASH && w->boat.x == x && !w->skier_visible);
    app_game_set_pads(g, &p);
    CHECK(!w->paused);
    run_while(g, APP_GAME_PHASE_CRASH, 30 * 5);
    CHECK(w->phase == APP_GAME_PHASE_INTRO && w->skier_visible && w->lives == 2);
    app_game_destroy(&g);
    return 0;
}

/* Tests place hazards directly in the borrowed world: the model reads its
 * items back from there. Everything else is cleared so random spawns can't
 * interfere. A hazard with speed 0 sits on the skier for as long as needed. */
static app_game_world_t *edit(app_game_handle_t g)
{
    return (app_game_world_t *)app_game_world(g);
}

static void place_on_skier(app_game_handle_t g, app_game_item_kind_t kind)
{
    app_game_world_t *w = edit(g);
    for (int i = 0; i < APP_GAME_MAX_ITEMS; ++i) {
        w->items[i].alive = false;
    }
    w->items[0] = (app_game_item_t) {{w->skier.x, w->skier.y + 10.0f}, 0.0f, kind, true, false};
}

static void tick(app_game_handle_t g, const app_game_pads_t *p, int ticks)
{
    for (int i = 0; i < ticks; ++i) {
        app_game_set_pads(g, p);
        app_game_update(g);
    }
}

/* Start a solo joystick run and tow the skier in, without hopping. */
static int start_solo_run(app_game_handle_t g)
{
    app_game_set_pad_enabled(g, true);
    const app_game_pads_t a = solo(APP_GAME_SLOT_CONNECTED, 0.0f, 0.0f, true, false);
    app_game_set_pads(g, &a);
    const app_game_world_t *w = app_game_world(g);
    CHECK(w->phase == APP_GAME_PHASE_INTRO && !w->hopping);   /* A started, didn't hop. */
    run_while(g, APP_GAME_PHASE_INTRO, 30 * 5);
    CHECK(w->phase == APP_GAME_PHASE_PLAY && !w->hopping && w->hop_cooldown == 0.0f);
    return 0;
}

/* Solo P1's A hops: 0.5 s in the air, then a 3 s cooldown during which A does
 * nothing. Buoys and fins pass under, score the bonus once and can't hit after
 * the landing; a rock still hits a hopping skier. */
static int test_hop(void)
{
    app_game_handle_t g = NULL;
    CHECK(app_game_create(&CONFIG, &g) == APP_GAME_OK);
    const app_game_world_t *w = app_game_world(g);
    CHECK(start_solo_run(g) == 0);
    const app_game_pads_t idle = solo(APP_GAME_SLOT_CONNECTED, 0.0f, 0.0f, false, false);
    const app_game_pads_t a = solo(APP_GAME_SLOT_CONNECTED, 0.0f, 0.0f, true, false);

    /* A buoy right on the skier's line: hop over it. */
    place_on_skier(g, APP_GAME_ITEM_BUOY);
    uint32_t score = w->score;
    tick(g, &a, 1);
    CHECK(w->hopping && w->lives == 3 && w->skier_visible);
    CHECK(w->items[0].alive && w->items[0].cleared && w->hops_cleared == 1);
    CHECK(w->score >= score + APP_GAME_HOP_BONUS && w->score < score + APP_GAME_HOP_BONUS + 10U);
    CHECK(w->popups[0].life > 0.0f && w->popups[0].value == APP_GAME_HOP_BONUS);
    /* Still over it for the rest of the hop and after landing: no second bonus, no hit. */
    int air = 1;
    for (; air < 30 && w->hopping; ++air) {
        tick(g, &idle, 1);
    }
    CHECK(air >= 14 && air <= 16);                     /* 0.5 s at 30 Hz. */
    CHECK(!w->hopping && w->hop_cooldown > 0.9f);
    score = w->score;
    tick(g, &idle, 5);
    CHECK(w->lives == 3 && w->hops_cleared == 1 && w->score < score + 50U);

    /* Cooldown: A does nothing until 3 s after the landing. */
    tick(g, &a, 1);
    CHECK(!w->hopping);
    int cool = 6;
    for (; cool < 120 && w->hop_cooldown > 0.0f; ++cool) {
        tick(g, &idle, 1);
    }
    CHECK(cool >= 88 && cool <= 93);                   /* About 3 s at 30 Hz. */

    /* A fin passes under too. */
    place_on_skier(g, APP_GAME_ITEM_FIN);
    tick(g, &a, 1);
    CHECK(w->hopping && w->items[0].cleared && w->hops_cleared == 2 && w->lives == 3);
    tick(g, &idle, 30 * 4);
    CHECK(!w->hopping && w->hop_cooldown == 0.0f && w->lives == 3);

    /* A rock still hits a hopping skier. */
    place_on_skier(g, APP_GAME_ITEM_ROCK);
    edit(g)->items[0].pos.x = w->skier.x + 40.0f;     /* Not touching yet. */
    tick(g, &a, 1);
    CHECK(w->hopping);
    edit(g)->items[0].pos.x = w->skier.x;
    tick(g, &idle, 1);
    CHECK(w->phase == APP_GAME_PHASE_CRASH && w->lives == 2 && w->hops_cleared == 2);
    CHECK(!w->hopping && w->hop_cooldown == 0.0f);   /* The next skier starts ready. */
    app_game_destroy(&g);
    return 0;
}

/* Without a hop a buoy hits as before. */
static int test_buoy_hits_without_hop(void)
{
    app_game_handle_t g = NULL;
    CHECK(app_game_create(&CONFIG, &g) == APP_GAME_OK);
    const app_game_world_t *w = app_game_world(g);
    CHECK(start_solo_run(g) == 0);
    place_on_skier(g, APP_GAME_ITEM_BUOY);
    const app_game_pads_t idle = solo(APP_GAME_SLOT_CONNECTED, 0.0f, 0.0f, false, false);
    tick(g, &idle, 1);
    CHECK(w->phase == APP_GAME_PHASE_CRASH && w->lives == 2 && w->hops_cleared == 0);
    app_game_destroy(&g);
    return 0;
}

/* The A press that resumes from pause doesn't also hop; START and A in the
 * same tick during a run hop and pause. A during the intro does nothing. */
static int test_resume_does_not_hop(void)
{
    app_game_handle_t g = NULL;
    CHECK(app_game_create(&CONFIG, &g) == APP_GAME_OK);
    const app_game_world_t *w = app_game_world(g);
    app_game_set_pad_enabled(g, true);
    const app_game_pads_t a = solo(APP_GAME_SLOT_CONNECTED, 0.0f, 0.0f, true, false);
    const app_game_pads_t start = start_press();
    app_game_set_pads(g, &a);
    CHECK(w->phase == APP_GAME_PHASE_INTRO);
    tick(g, &a, 5);
    CHECK(w->phase == APP_GAME_PHASE_INTRO && !w->hopping && w->hop_cooldown == 0.0f);
    run_while(g, APP_GAME_PHASE_INTRO, 30 * 5);
    app_game_set_pads(g, &start);
    CHECK(w->paused);
    tick(g, &a, 1);
    CHECK(!w->paused && !w->hopping && w->hop_cooldown == 0.0f);
    app_game_pads_t both = solo(APP_GAME_SLOT_CONNECTED, 0.0f, 0.0f, true, true);
    tick(g, &both, 1);
    CHECK(w->paused && w->hopping);
    app_game_destroy(&g);
    return 0;
}

int main(void)
{
    if (test_run_to_game_over() || test_joystick() ||
            test_pause_during_intro() || test_pause_during_crash() ||
            test_hop() || test_buoy_hits_without_hop() || test_resume_does_not_hop()) {
        return 1;
    }
    printf("ok\n");
    return 0;
}
