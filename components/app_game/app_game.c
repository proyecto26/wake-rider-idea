// SPDX-License-Identifier: MIT
/* Wake Rider rules: a boat tows a water-skier across scrolling lanes while
 * buoys, rocks and fins drift in from the right. Pure C, no rendering. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "include/app_game.h"

/* Layout, in pixels. The top band holds the HUD. */
#define WATER_TOP            88.0f
#define LANE_HEIGHT          64.0f
#define BOAT_MIN_X           130.0f
#define BOAT_MAX_X           440.0f
#define BOAT_MIN_Y           (WATER_TOP + 8.0f)
#define BOAT_MAX_Y           456.0f
#define BOAT_HOME_X          150.0f
#define BOAT_ENTER_X         (-60.0f)
#define BOAT_EXIT_MARGIN     60.0f

/* Motion, in pixels per second (squared for accelerations). */
#define STEER_STIFFNESS      9.0f     /* Spring toward the finger, 1/s^2. */
#define TOUCH_OFFSET_Y       36.0f    /* Keep the boat visible above the finger. */
#define STEER_DAMPING        5.5f     /* 1/s. */
#define BOAT_MAX_SPEED       320.0f
#define INTRO_SPEED          200.0f
#define CRASH_SPEED          380.0f
#define LANE_BASE_SPEED      90.0f
#define LANE_SPEED_STEP      22.0f

/* Tow rope: the skier trails on a fixed-length rope, swinging within limits. */
#define ROPE_LENGTH          110.0f
#define ROPE_MAX_SIN         0.6428f  /* sin(40 degrees). */
#define SKIER_STIFFNESS      10.0f
#define SKIER_DAMPING        3.0f

/* Hit boxes, half extents around each anchor. */
#define SKIER_HALF_W         9.0f
#define SKIER_HALF_H         5.0f
#define ITEM_HALF_W          8.0f
#define ITEM_HALF_H          5.0f
#define FIN_HALF_W           15.0f

/* Spawning, in milliseconds. */
#define SPAWN_MIN_MS         500
#define SPAWN_MAX_MS         1500
#define SPAWN_FLOOR_MS       100
#define SPAWN_STEP_MS        10
#define SPAWN_STEP_EVERY     10
#define SPAWN_CRASH_RELIEF   200
#define IDLE_AIM_MS          1500     /* No touch this long: aim one at the skier. */
#define IDLE_SPEED           25.0f    /* Boat slower than this counts as idle. */
#define START_LIVES          3

/* Tilt steering: accelerometer offset from the neutral pose, in g. Signs map the
 * sensor axes to screen axes; flip one if the boat moves the wrong way. */
#define TILT_SIGN_X          (-1.0f)  /* Sensor X is mirrored relative to the screen. */
#define TILT_SIGN_Y          1.0f
#define TILT_DEADZONE_G      0.05f
#define TILT_FULL_G          0.35f    /* About 20 degrees reaches full speed. */
#define TILT_RESPONSE        6.0f     /* Velocity tracking rate, 1/s. */
#define PAD_DEADZONE         0.05f    /* The joystick applies its own; this trims noise. */

#define SPRAY_LIFETIME_S     0.5f
#define SPRAY_PER_TICK       2
#define POPUP_LIFETIME_S     0.8f

struct app_game {
    app_game_config_t config;
    app_game_world_t world;
    float dt;
    float boat_vx, boat_vy;
    float skier_vy;
    int32_t pointer_x, pointer_y;
    bool pointer_down;
    bool press_latched;          /* Ignore a held press carried across screens. */
    uint32_t rng;
    int32_t spawn_timer_ms;
    int32_t spawn_min_ms, spawn_max_ms;
    uint32_t spawn_count;
    int32_t idle_ms;
    float tilt_x, tilt_y;        /* Latest sample, g. */
    float tilt_zero_x, tilt_zero_y;
    float pad_x, pad_y;          /* Steering stick, -1..1, screen axes (y down). */
    bool pad_steers;             /* A connected joystick owns the steering this tick. */
    int32_t silent_ms[APP_GAME_PLAYERS];  /* How long each slot has been reconnecting. */
    int32_t notice_ms;           /* Time left on the join confirmation. */
    int32_t hop_ms;              /* Air time left; 0 on the water. */
    int32_t hop_cooldown_ms;     /* Time until the next hop; counts after landing. */
};

static uint32_t rng_next(app_game_handle_t g)
{
    uint32_t x = g->rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g->rng = x;
    return x;
}

static int32_t rng_between(app_game_handle_t g, int32_t lo, int32_t hi)
{
    return lo + (int32_t)(rng_next(g) % (uint32_t)(hi - lo + 1));
}

static float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static int lane_of(float y)
{
    int lane = (int)((y - WATER_TOP) / LANE_HEIGHT);
    return lane < 0 ? 0 : (lane >= APP_GAME_LANES ? APP_GAME_LANES - 1 : lane);
}

static float lane_speed(int lane)
{
    return LANE_BASE_SPEED + LANE_SPEED_STEP * (float)lane;
}

static void place_skier_behind_boat(app_game_handle_t g)
{
    app_game_world_t *w = &g->world;
    w->skier.x = w->boat.x - ROPE_LENGTH;
    w->skier.y = w->boat.y;
    g->skier_vy = 0.0f;
    g->hop_ms = 0;
    g->hop_cooldown_ms = 0;
    w->hopping = false;
    w->hop = 0.0f;
    w->hop_cooldown = 0.0f;
}

static void begin_intro(app_game_handle_t g)
{
    app_game_world_t *w = &g->world;
    w->phase = APP_GAME_PHASE_INTRO;
    w->boat.x = BOAT_ENTER_X;
    w->boat.y = WATER_TOP + LANE_HEIGHT * 3.0f;
    g->boat_vx = INTRO_SPEED;
    g->boat_vy = 0.0f;
    w->skier_visible = true;
    place_skier_behind_boat(g);
}

static void start_run(app_game_handle_t g)
{
    app_game_world_t *w = &g->world;
    for (int i = 0; i < APP_GAME_MAX_ITEMS; ++i) {
        w->items[i].alive = false;
    }
    w->score = 0;
    w->hops_cleared = 0;
    w->lives = START_LIVES;
    g->spawn_min_ms = SPAWN_MIN_MS;
    g->spawn_max_ms = SPAWN_MAX_MS;
    g->spawn_count = 0;
    g->idle_ms = 0;
    g->tilt_zero_x = g->tilt_x;   /* Calibrate: however it is held now is level. */
    g->tilt_zero_y = g->tilt_y;
    begin_intro(g);
}

static void init_waves(app_game_handle_t g)
{
    app_game_world_t *w = &g->world;
    for (int lane = 0; lane < APP_GAME_LANES; ++lane) {
        for (int i = 0; i < APP_GAME_WAVES_PER_LANE; ++i) {
            w->waves[lane][i].x = (float)rng_between(g, 0, g->config.width);
            w->waves[lane][i].y = WATER_TOP + LANE_HEIGHT * (float)lane +
                                  (float)rng_between(g, 6, (int32_t)LANE_HEIGHT - 6);
        }
    }
}

static void spawn_item(app_game_handle_t g, float y)
{
    static const app_game_item_kind_t mix[] = {
        APP_GAME_ITEM_BUOY, APP_GAME_ITEM_BUOY, APP_GAME_ITEM_BUOY,
        APP_GAME_ITEM_ROCK, APP_GAME_ITEM_ROCK, APP_GAME_ITEM_ROCK,
        APP_GAME_ITEM_FIN,
    };
    for (int i = 0; i < APP_GAME_MAX_ITEMS; ++i) {
        app_game_item_t *item = &g->world.items[i];
        if (!item->alive) {
            item->alive = true;
            item->cleared = false;
            item->kind = mix[rng_next(g) % (sizeof(mix) / sizeof(mix[0]))];
            item->pos.x = (float)g->config.width + 24.0f;
            item->pos.y = clampf(y, BOAT_MIN_Y, BOAT_MAX_Y);
            item->speed = lane_speed(lane_of(item->pos.y));
            return;
        }
    }
}

static void schedule_spawns(app_game_handle_t g, int32_t step_ms)
{
    g->spawn_timer_ms -= step_ms;
    if (g->spawn_timer_ms > 0) {
        return;
    }
    spawn_item(g, (float)rng_between(g, (int32_t)BOAT_MIN_Y, (int32_t)BOAT_MAX_Y));
    if (++g->spawn_count % SPAWN_STEP_EVERY == 0 && g->spawn_min_ms > SPAWN_FLOOR_MS) {
        g->spawn_min_ms -= SPAWN_STEP_MS;
        g->spawn_max_ms -= SPAWN_STEP_MS;
    }
    /* Cruising without steering invites a hazard aimed straight at the skier. */
    if (g->idle_ms > IDLE_AIM_MS) {
        g->idle_ms = 0;
        spawn_item(g, g->world.skier.y);
    }
    g->spawn_timer_ms = rng_between(g, g->spawn_min_ms, g->spawn_max_ms);
}

static void emit_spray(app_game_handle_t g, float x, float y, int count, float spread)
{
    for (int i = 0; i < APP_GAME_MAX_SPRAY && count > 0; ++i) {
        app_game_spray_t *p = &g->world.spray[i];
        if (p->life <= 0.0f) {
            p->pos.x = x;
            p->pos.y = y + (float)rng_between(g, -3, 3);
            p->vx = -(float)rng_between(g, 60, 150);
            p->vy = (float)rng_between(g, -(int32_t)spread, (int32_t)spread);
            p->life = 1.0f;
            --count;
        }
    }
}

static void update_spray(app_game_handle_t g)
{
    for (int i = 0; i < APP_GAME_MAX_SPRAY; ++i) {
        app_game_spray_t *p = &g->world.spray[i];
        if (p->life > 0.0f) {
            p->pos.x += p->vx * g->dt;
            p->pos.y += p->vy * g->dt;
            p->life -= g->dt / SPRAY_LIFETIME_S;
        }
    }
}

static void add_popup(app_game_handle_t g, app_game_point_t at, uint32_t value)
{
    app_game_popup_t *slot = &g->world.popups[0];
    for (int i = 0; i < APP_GAME_MAX_POPUPS; ++i) {
        app_game_popup_t *p = &g->world.popups[i];
        if (p->life < slot->life) {
            slot = p;                          /* A free one, or else the oldest. */
        }
    }
    *slot = (app_game_popup_t) {at, value, 1.0f};
}

static void update_popups(app_game_handle_t g)
{
    for (int i = 0; i < APP_GAME_MAX_POPUPS; ++i) {
        app_game_popup_t *p = &g->world.popups[i];
        if (p->life > 0.0f) {
            p->life -= g->dt / POPUP_LIFETIME_S;
        }
    }
}

static void update_waves(app_game_handle_t g)
{
    app_game_world_t *w = &g->world;
    for (int lane = 0; lane < APP_GAME_LANES; ++lane) {
        for (int i = 0; i < APP_GAME_WAVES_PER_LANE; ++i) {
            app_game_point_t *wave = &w->waves[lane][i];
            wave->x -= lane_speed(lane) * g->dt;
            if (wave->x < -24.0f) {
                wave->x = (float)g->config.width + (float)rng_between(g, 0, 48);
            }
        }
    }
}

static float tilt_axis(float offset_g)
{
    const float magnitude = fabsf(offset_g);
    if (magnitude < TILT_DEADZONE_G) {
        return 0.0f;
    }
    const float scaled = (magnitude - TILT_DEADZONE_G) / (TILT_FULL_G - TILT_DEADZONE_G);
    return offset_g < 0.0f ? -clampf(scaled, 0.0f, 1.0f) : clampf(scaled, 0.0f, 1.0f);
}

static void steer_boat(app_game_handle_t g)
{
    app_game_world_t *w = &g->world;
    const bool pad = w->pad_enabled && g->pad_steers;
    if (g->pointer_down && !g->press_latched) {
        /* Touch wins: a damped spring toward the finger. */
        const float ax = STEER_STIFFNESS * ((float)g->pointer_x - w->boat.x);
        const float ay = STEER_STIFFNESS * ((float)g->pointer_y - TOUCH_OFFSET_Y - w->boat.y);
        g->boat_vx += (ax - STEER_DAMPING * g->boat_vx) * g->dt;
        g->boat_vy += (ay - STEER_DAMPING * g->boat_vy) * g->dt;
    } else if (pad) {
        /* Joystick: the stick sets a target velocity, like tilt. */
        const float sx = fabsf(g->pad_x) < PAD_DEADZONE ? 0.0f : clampf(g->pad_x, -1.0f, 1.0f);
        const float sy = fabsf(g->pad_y) < PAD_DEADZONE ? 0.0f : clampf(g->pad_y, -1.0f, 1.0f);
        g->boat_vx += (BOAT_MAX_SPEED * sx - g->boat_vx) * TILT_RESPONSE * g->dt;
        g->boat_vy += (BOAT_MAX_SPEED * sy - g->boat_vy) * TILT_RESPONSE * g->dt;
    } else if (w->tilt_enabled) {
        /* Tilt sets a target velocity; the boat eases toward it. */
        const float tx = BOAT_MAX_SPEED * tilt_axis(TILT_SIGN_X * (g->tilt_x - g->tilt_zero_x));
        const float ty = BOAT_MAX_SPEED * tilt_axis(TILT_SIGN_Y * (g->tilt_y - g->tilt_zero_y));
        g->boat_vx += (tx - g->boat_vx) * TILT_RESPONSE * g->dt;
        g->boat_vy += (ty - g->boat_vy) * TILT_RESPONSE * g->dt;
    } else {
        g->boat_vx -= STEER_DAMPING * g->boat_vx * g->dt;
        g->boat_vy -= STEER_DAMPING * g->boat_vy * g->dt;
    }
    g->boat_vx = clampf(g->boat_vx, -BOAT_MAX_SPEED, BOAT_MAX_SPEED);
    g->boat_vy = clampf(g->boat_vy, -BOAT_MAX_SPEED, BOAT_MAX_SPEED);
    w->boat.x += g->boat_vx * g->dt;
    w->boat.y += g->boat_vy * g->dt;
    if (w->boat.x < BOAT_MIN_X || w->boat.x > BOAT_MAX_X) {
        w->boat.x = clampf(w->boat.x, BOAT_MIN_X, BOAT_MAX_X);
        g->boat_vx = 0.0f;
    }
    if (w->boat.y < BOAT_MIN_Y || w->boat.y > BOAT_MAX_Y) {
        w->boat.y = clampf(w->boat.y, BOAT_MIN_Y, BOAT_MAX_Y);
        g->boat_vy = 0.0f;
    }
}

/* The skier is a damped mass on a rope of fixed length: its vertical offset
 * lags the boat, and the horizontal gap follows from the rope length. */
static void tow_skier(app_game_handle_t g)
{
    app_game_world_t *w = &g->world;
    float dy = w->skier.y - w->boat.y;
    g->skier_vy += (-SKIER_STIFFNESS * dy - SKIER_DAMPING * g->skier_vy) * g->dt;
    dy += g->skier_vy * g->dt;
    const float max_dy = ROPE_LENGTH * ROPE_MAX_SIN;
    if (dy < -max_dy || dy > max_dy) {
        dy = clampf(dy, -max_dy, max_dy);
        g->skier_vy = 0.0f;
    }
    w->skier.y = w->boat.y + dy;
    w->skier.x = w->boat.x - sqrtf(ROPE_LENGTH * ROPE_LENGTH - dy * dy);
}

/* A hop needs the skier on the water during play and the cooldown over. */
static bool try_hop(app_game_handle_t g)
{
    const app_game_world_t *w = &g->world;
    if (w->phase != APP_GAME_PHASE_PLAY || !w->skier_visible || g->hop_ms > 0 || g->hop_cooldown_ms > 0) {
        return false;
    }
    g->hop_ms = APP_GAME_HOP_AIR_MS;
    g->world.hopping = true;
    g->world.hop = 0.0f;
    return true;
}

static void update_hop(app_game_handle_t g, int32_t step_ms)
{
    app_game_world_t *w = &g->world;
    if (g->hop_ms > 0) {
        g->hop_ms -= step_ms;
        if (g->hop_ms <= 0) {
            g->hop_ms = 0;
            g->hop_cooldown_ms = APP_GAME_HOP_COOLDOWN_MS;   /* Landed. */
        }
    } else if (g->hop_cooldown_ms > 0) {
        g->hop_cooldown_ms = g->hop_cooldown_ms > step_ms ? g->hop_cooldown_ms - step_ms : 0;
    }
    w->hopping = g->hop_ms > 0;
    w->hop = w->hopping ? 1.0f - (float)g->hop_ms / (float)APP_GAME_HOP_AIR_MS : 0.0f;
    w->hop_cooldown = (float)g->hop_cooldown_ms / (float)APP_GAME_HOP_COOLDOWN_MS;
}

static bool skier_hits(const app_game_world_t *w, const app_game_item_t *item)
{
    const float half_w = item->kind == APP_GAME_ITEM_FIN ? FIN_HALF_W : ITEM_HALF_W;
    return fabsf(item->pos.x - w->skier.x) < half_w + SKIER_HALF_W &&
           fabsf(item->pos.y - (w->skier.y + 10.0f)) < ITEM_HALF_H + SKIER_HALF_H;
}

static void lose_skier(app_game_handle_t g)
{
    app_game_world_t *w = &g->world;
    emit_spray(g, w->skier.x, w->skier.y + 8.0f, 16, 120.0f);
    w->skier_visible = false;
    g->hop_ms = g->hop_cooldown_ms = 0;
    w->hopping = false;
    w->hop = w->hop_cooldown = 0.0f;
    if (w->lives > 0) {
        --w->lives;
    }
    if (w->score > w->best) {
        w->best = w->score;
    }
    g->spawn_min_ms += SPAWN_CRASH_RELIEF;
    g->spawn_max_ms += SPAWN_CRASH_RELIEF;
    g->boat_vx = CRASH_SPEED;
    g->boat_vy = 0.0f;
    w->phase = APP_GAME_PHASE_CRASH;
}

static void update_items(app_game_handle_t g)
{
    app_game_world_t *w = &g->world;
    for (int i = 0; i < APP_GAME_MAX_ITEMS; ++i) {
        app_game_item_t *item = &w->items[i];
        if (!item->alive) {
            continue;
        }
        item->pos.x -= item->speed * g->dt;
        if (item->pos.x < -32.0f) {
            item->alive = false;
        } else if (w->phase != APP_GAME_PHASE_PLAY || !w->skier_visible || item->cleared || !skier_hits(w, item)) {
            continue;
        } else if (g->hop_ms > 0 && item->kind != APP_GAME_ITEM_ROCK) {
            /* Low hazards pass under a hopping skier, once: the bonus is scored
             * here and the hazard can't hit after the landing. */
            item->cleared = true;
            w->score += APP_GAME_HOP_BONUS;
            ++w->hops_cleared;
            add_popup(g, (app_game_point_t) {w->skier.x + 40.0f, w->skier.y - 40.0f}, APP_GAME_HOP_BONUS);
        } else {
            item->alive = false;
            lose_skier(g);
        }
    }
}

static void update_phase(app_game_handle_t g, int32_t step_ms)
{
    app_game_world_t *w = &g->world;
    switch (w->phase) {
    case APP_GAME_PHASE_INTRO:
        w->boat.x += g->boat_vx * g->dt;
        tow_skier(g);
        if (w->boat.x >= BOAT_HOME_X) {
            g->boat_vx = 0.0f;
            g->spawn_timer_ms = g->spawn_max_ms;
            w->phase = APP_GAME_PHASE_PLAY;
        }
        break;
    case APP_GAME_PHASE_PLAY:
        steer_boat(g);
        g->idle_ms = fabsf(g->boat_vx) + fabsf(g->boat_vy) > IDLE_SPEED ? 0 : g->idle_ms + step_ms;
        tow_skier(g);
        update_hop(g, step_ms);
        schedule_spawns(g, step_ms);
        /* Further lanes run faster, so riding low scores more. */
        w->score += (uint32_t)lane_of(w->skier.y) + 1U;
        break;
    case APP_GAME_PHASE_CRASH:
        w->boat.x += g->boat_vx * g->dt;
        if (w->boat.x > (float)g->config.width + BOAT_EXIT_MARGIN) {
            if (w->lives == 0) {
                w->phase = APP_GAME_PHASE_OVER;
                g->press_latched = g->pointer_down;
            } else {
                begin_intro(g);
            }
        }
        break;
    case APP_GAME_PHASE_MENU:
    case APP_GAME_PHASE_OVER:
    default:
        break;
    }
    if (w->phase != APP_GAME_PHASE_MENU && w->phase != APP_GAME_PHASE_OVER) {
        emit_spray(g, w->boat.x - 4.0f, w->boat.y + 4.0f, SPRAY_PER_TICK, 50.0f);
    }
}

app_game_err_t app_game_create(const app_game_config_t *config, app_game_handle_t *ret_handle)
{
    if (!ret_handle) {
        return APP_GAME_INVALID_ARGUMENT;
    }
    *ret_handle = NULL;
    if (!config || !config->width || !config->height || !config->tick_hz || config->tick_hz > 240) {
        return APP_GAME_INVALID_ARGUMENT;
    }
    app_game_handle_t game = calloc(1, sizeof(*game));
    if (!game) {
        return APP_GAME_NO_MEMORY;
    }
    game->config = *config;
    game->dt = 1.0f / (float)config->tick_hz;
    game->world.water_top = WATER_TOP;
    game->world.lane_height = LANE_HEIGHT;
    game->world.tilt_enabled = true;
    game->world.channel = APP_GAME_DEFAULT_CHANNEL;
    app_game_reset(game);
    *ret_handle = game;
    return APP_GAME_OK;
}

void app_game_destroy(app_game_handle_t *handle)
{
    if (handle) {
        free(*handle);
        *handle = NULL;
    }
}

void app_game_reset(app_game_handle_t game)
{
    if (!game) {
        return;
    }
    const uint32_t best = game->world.best;
    const bool tilt = game->world.tilt_enabled;
    const bool pad = game->world.pad_enabled;
    app_game_world_t *w = &game->world;
    memset(w->items, 0, sizeof(w->items));
    memset(w->spray, 0, sizeof(w->spray));
    memset(w->popups, 0, sizeof(w->popups));
    w->phase = APP_GAME_PHASE_MENU;
    w->tick = 0;
    w->score = 0;
    w->best = best;
    w->tilt_enabled = tilt;
    w->pad_enabled = pad;
    w->lives = START_LIVES;
    w->paused = false;
    w->skier_visible = false;
    game->rng = game->config.seed ? game->config.seed : 0x2545F491U;
    game->press_latched = game->pointer_down;
    w->boat.x = BOAT_ENTER_X;
    w->boat.y = WATER_TOP + LANE_HEIGHT * 3.0f;
    place_skier_behind_boat(game);
    init_waves(game);
}

void app_game_set_paused(app_game_handle_t game, bool paused)
{
    if (game) {
        game->world.paused = paused;
    }
}

static bool inside(int32_t x, int32_t y, int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return x >= bx && x < bx + bw && y >= by && y < by + bh;
}

/* Pause menu: Resume re-levels tilt to the current grip, Tilt toggles steering,
 * PAD and CH share a row, Quit returns to the title screen. Every press here is latched so it never steers. */
static void handle_pause_menu(app_game_handle_t game, int32_t x, int32_t y)
{
    const int32_t bx = APP_GAME_MENU_BUTTON_X, bw = APP_GAME_MENU_BUTTON_W, bh = APP_GAME_MENU_BUTTON_H;
    game->press_latched = true;
    if (inside(x, y, bx, APP_GAME_MENU_RESUME_Y, bw, bh)) {
        game->tilt_zero_x = game->tilt_x;
        game->tilt_zero_y = game->tilt_y;
        game->world.paused = false;
    } else if (inside(x, y, bx, APP_GAME_MENU_TILT_Y, bw, bh)) {
        game->world.tilt_enabled = !game->world.tilt_enabled;
    } else if (inside(x, y, bx, APP_GAME_MENU_PAD_Y, APP_GAME_MENU_PAD_W, bh)) {
        app_game_set_pad_enabled(game, !game->world.pad_enabled);
    } else if (inside(x, y, APP_GAME_MENU_CH_X, APP_GAME_MENU_PAD_Y, APP_GAME_MENU_CH_W, bh)) {
        app_game_next_channel(game);
    } else if (inside(x, y, bx, APP_GAME_MENU_QUIT_Y, bw, bh)) {
        if (game->world.score > game->world.best) {
            game->world.best = game->world.score;
        }
        app_game_reset(game);
    }
}

void app_game_set_pointer(app_game_handle_t game, int32_t x, int32_t y, bool pressed)
{
    if (!game) {
        return;
    }
    const int32_t max_x = game->config.width - 1, max_y = game->config.height - 1;
    game->pointer_x = x < 0 ? 0 : (x > max_x ? max_x : x);
    game->pointer_y = y < 0 ? 0 : (y > max_y ? max_y : y);
    const bool new_press = pressed && !game->pointer_down && !game->press_latched;
    game->pointer_down = pressed;
    if (!pressed) {
        game->press_latched = false;
    }
    if (!new_press) {
        return;
    }
    app_game_world_t *w = &game->world;
    if (w->paused) {
        handle_pause_menu(game, x, y);
    } else if (w->phase == APP_GAME_PHASE_MENU || w->phase == APP_GAME_PHASE_OVER) {
        if (inside(x, y, APP_GAME_TILT_BUTTON_X, APP_GAME_TILT_BUTTON_Y,
                   APP_GAME_TILT_BUTTON_W, APP_GAME_TILT_BUTTON_H)) {
            w->tilt_enabled = !w->tilt_enabled;
        } else if (inside(x, y, APP_GAME_PAD_BUTTON_X, APP_GAME_TILT_BUTTON_Y,
                          APP_GAME_TILT_BUTTON_W, APP_GAME_TILT_BUTTON_H)) {
            app_game_set_pad_enabled(game, !w->pad_enabled);
        } else if (inside(x, y, APP_GAME_CH_BUTTON_X, APP_GAME_TILT_BUTTON_Y,
                          APP_GAME_CH_BUTTON_W, APP_GAME_TILT_BUTTON_H)) {
            app_game_next_channel(game);
        } else {
            start_run(game);
        }
    } else if (inside(x, y, APP_GAME_PAUSE_BUTTON_X, APP_GAME_PAUSE_BUTTON_Y,
                      APP_GAME_PAUSE_BUTTON_W, APP_GAME_PAUSE_BUTTON_H)) {
        w->paused = true;
        game->press_latched = true;   /* This touch must not steer. */
    }
}

void app_game_set_tilt(app_game_handle_t game, float x_g, float y_g)
{
    if (game) {
        game->tilt_x = x_g;
        game->tilt_y = y_g;
    }
}

void app_game_set_tilt_enabled(app_game_handle_t game, bool enabled)
{
    if (game) {
        game->world.tilt_enabled = enabled;
    }
}

void app_game_next_channel(app_game_handle_t game)
{
    if (!game) {
        return;
    }
    const uint8_t ch = game->world.channel;
    game->world.channel = ch == 1U ? 6U : (ch == 6U ? 11U : 1U);
}

void app_game_set_pad_enabled(app_game_handle_t game, bool enabled)
{
    if (!game) {
        return;
    }
    game->world.pad_enabled = enabled;
    if (!enabled) {
        game->world.pad_status = APP_GAME_PAD_OFF;
        memset(game->world.pad_slot, 0, sizeof(game->world.pad_slot));
        memset(game->silent_ms, 0, sizeof(game->silent_ms));
        game->world.steer_player = game->world.hop_player = game->world.joined_player = 0;
        game->world.join_notice = 0.0f;
        game->notice_ms = 0;
        game->pad_x = game->pad_y = 0.0f;
        game->pad_steers = false;
    }
}

/* Presses of one tick, resolved against the phase at the start of the tick:
 * on a card A starts a run; while paused A or START resumes; during a run
 * START pauses and A hops. A press that starts or resumes never also hops. */
static void resolve_buttons(app_game_handle_t game, bool a_pressed, bool hop_pressed, bool start_pressed)
{
    app_game_world_t *w = &game->world;
    if (w->paused) {
        if (a_pressed || start_pressed) {
            game->tilt_zero_x = game->tilt_x;
            game->tilt_zero_y = game->tilt_y;
            w->paused = false;
        }
        return;
    }
    if (w->phase == APP_GAME_PHASE_MENU || w->phase == APP_GAME_PHASE_OVER) {
        if (a_pressed) {
            start_run(game);
        }
        return;
    }
    if (hop_pressed) {
        (void)try_hop(game);
    }
    if (start_pressed) {
        w->paused = true;
    }
}

/* A player holds a role while connected and for a short silence after. */
static bool holds_role(const struct app_game *game, const app_game_pad_t *slot, int index)
{
    return slot[index].status == APP_GAME_SLOT_CONNECTED ||
           (slot[index].status == APP_GAME_SLOT_RECONNECTING && game->silent_ms[index] <= APP_GAME_HANDOVER_MS);
}

static void track_slots(app_game_handle_t game, const app_game_pads_t *pads, int32_t step_ms)
{
    app_game_world_t *w = &game->world;
    game->notice_ms = game->notice_ms > step_ms ? game->notice_ms - step_ms : 0;
    if (game->notice_ms == 0) {
        w->joined_player = 0;
    }
    for (int i = 0; i < APP_GAME_PLAYERS; ++i) {
        const app_game_slot_status_t now = pads->slot[i].status;
        if (now == APP_GAME_SLOT_CONNECTED && w->pad_slot[i] == APP_GAME_SLOT_EMPTY) {
            w->joined_player = (uint8_t)(i + 1);
            game->notice_ms = APP_GAME_JOIN_NOTICE_MS;
        }
        game->silent_ms[i] = now == APP_GAME_SLOT_RECONNECTING ? game->silent_ms[i] + step_ms : 0;
        w->pad_slot[i] = now;
    }
    w->join_notice = (float)game->notice_ms / (float)APP_GAME_JOIN_NOTICE_MS;
}

/* The receiver reports each press once (also one that came and went between
 * two ticks) and never reports a held button as a new press after a silence,
 * so presses are used as they come. Everything is decided here, once per tick. */
void app_game_set_pads(app_game_handle_t game, const app_game_pads_t *pads)
{
    if (!game || !pads || !game->world.pad_enabled) {
        return;
    }
    app_game_world_t *w = &game->world;
    const app_game_pad_t *slot = pads->slot;
    w->pad_status = pads->radio;
    track_slots(game, pads, (int32_t)(1000U / game->config.tick_hz));

    /* Steering: P1, or P2 once P1 has been gone for the handover time. Hop:
     * P2, or P1 while P2 is absent or has been gone that long. */
    int steer = -1, hop = -1;
    if (slot[0].status == APP_GAME_SLOT_CONNECTED) {
        steer = 0;
    } else if (!holds_role(game, slot, 0) && slot[1].status == APP_GAME_SLOT_CONNECTED) {
        steer = 1;
    }
    if (holds_role(game, slot, 1)) {
        hop = 1;
    } else if (holds_role(game, slot, 0)) {
        hop = 0;
    }
    w->steer_player = (uint8_t)(steer + 1);
    w->hop_player = (uint8_t)(hop + 1);
    game->pad_steers = steer >= 0;
    game->pad_x = game->pad_steers ? slot[steer].x : 0.0f;
    game->pad_y = game->pad_steers ? -slot[steer].y : 0.0f;   /* Stick up moves the boat up the screen. */

    bool a_any = false, start_any = false;
    for (int i = 0; i < APP_GAME_PLAYERS; ++i) {
        if (slot[i].status == APP_GAME_SLOT_CONNECTED) {
            a_any = a_any || slot[i].a_pressed;
            start_any = start_any || slot[i].start_pressed;
        }
    }
    const bool hop_pressed = hop >= 0 && slot[hop].status == APP_GAME_SLOT_CONNECTED && slot[hop].a_pressed;
    resolve_buttons(game, a_any, hop_pressed, start_any);
}

bool app_game_join_open(const app_game_world_t *w)
{
    return w && (w->paused || w->phase == APP_GAME_PHASE_MENU || w->phase == APP_GAME_PHASE_OVER);
}

void app_game_update(app_game_handle_t game)
{
    if (!game || game->world.paused) {
        return;
    }
    const int32_t step_ms = (int32_t)(1000U / game->config.tick_hz);
    ++game->world.tick;
    update_waves(game);
    update_phase(game, step_ms);
    update_items(game);
    update_spray(game);
    update_popups(game);
}

const app_game_world_t *app_game_world(app_game_handle_t game)
{
    return game ? &game->world : NULL;
}
