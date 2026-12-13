// SPDX-License-Identifier: MIT
/* Wake Rider drawing: vector primitives only, no texture assets. Everything is
 * read from the model's world view; nothing here changes game state. */
#include <math.h>
#include <stdbool.h>
#include "private/game_view.h"
#include "raylib_lite_raylib.h"

#define HUD_HEIGHT       56
#define HUD_INSET_X      56    /* Clear of the panel's rounded corners. */
#define MAX_DRAWABLES    (APP_GAME_MAX_ITEMS + 2)
/* Title card and pause panel, centered on the 480 x 480 screen. */
#define CARD_Y           90
#define CARD_H           300
#define PANEL_Y          90
#define PANEL_H          300
/* Joystick dots for P1 and P2, left of the three life rings. */
#define PAD_DOT_X        (APP_GAME_PAUSE_BUTTON_X - 18 - 3 * 22 - 26)
#define PAD_DOT_STEP     20
/* Player slots under the title card and the pause panel. */
#define SLOTS_Y          398
#define SLOTS_H          74
/* Hop control in the HUD: an A chip with a ring that fills during the cooldown. */
#define HOP_X            222
#define HOP_Y            28
#define HOP_R            13.0f
#define HOP_LIFT         20.0f  /* Pixels at the top of a hop. */
#define POPUP_RISE       22.0f

static const Color SKY_TOP     = {16, 42, 74, 255};
static const Color SEA_NEAR    = {18, 120, 168, 255};
static const Color SEA_FAR     = {10, 70, 128, 255};
static const Color LANE_TINT   = {255, 255, 255, 14};
static const Color FOAM        = {225, 246, 255, 255};
static const Color HULL        = {236, 70, 58, 255};
static const Color HULL_STRIPE = {250, 250, 250, 255};
static const Color GLASS       = {150, 220, 255, 255};
static const Color SKIN        = {246, 196, 150, 255};
static const Color SUIT        = {255, 196, 32, 255};
static const Color SKI         = {40, 40, 52, 255};
static const Color ROPE        = {250, 250, 240, 255};
static const Color BUOY        = {255, 128, 24, 255};
static const Color ROCK_DARK   = {92, 70, 54, 255};
static const Color ROCK_LIGHT  = {150, 116, 84, 255};
static const Color MOSS        = {86, 168, 92, 255};
static const Color FIN         = {96, 112, 128, 255};
static const Color TEXT_MAIN   = {255, 255, 255, 255};
static const Color TEXT_ACCENT = {255, 208, 64, 255};
static const Color SHADE       = {0, 0, 0, 140};
static const Color PAD_ON      = {80, 220, 120, 255};
static const Color WATER_SHADE = {4, 30, 56, 255};
static const Color P1_COLOR    = {255, 208, 64, 255};
static const Color P2_COLOR    = {110, 200, 255, 255};

typedef enum { DRAW_ITEM, DRAW_BOAT, DRAW_SKIER } drawable_kind_t;

typedef struct {
    float y;
    drawable_kind_t kind;
    const app_game_item_t *item;
} drawable_t;

/* Draw a filled triangle regardless of vertex order. */
static void tri(Vector2 a, Vector2 b, Vector2 c, Color color)
{
    const float cross = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (cross > 0.0f) {
        DrawTriangle(a, c, b, color);
    } else {
        DrawTriangle(a, b, c, color);
    }
}

static void text_centered(const char *text, int y, int size, Color color, int width)
{
    DrawText(text, (width - MeasureText(text, size)) / 2, y, size, color);
}

static void draw_sea(const app_game_world_t *w, int width, int height)
{
    const int top = (int)w->water_top;
    DrawRectangleGradientV(0, 0, width, top, SKY_TOP, SEA_FAR);
    DrawRectangleGradientV(0, top, width, height - top, SEA_FAR, SEA_NEAR);
    for (int lane = 1; lane < APP_GAME_LANES; lane += 2) {
        DrawRectangle(0, top + (int)(w->lane_height * (float)lane), width, (int)w->lane_height, LANE_TINT);
    }
    for (int lane = 0; lane < APP_GAME_LANES; ++lane) {
        for (int i = 0; i < APP_GAME_WAVES_PER_LANE; ++i) {
            const app_game_point_t *p = &w->waves[lane][i];
            const int x = (int)p->x, y = (int)p->y;
            DrawLine(x, y, x + 5, y - 2, FOAM);
            DrawLine(x + 5, y - 2, x + 10, y, FOAM);
        }
    }
}

static void draw_spray(const app_game_world_t *w)
{
    for (int i = 0; i < APP_GAME_MAX_SPRAY; ++i) {
        const app_game_spray_t *p = &w->spray[i];
        if (p->life > 0.0f) {
            DrawRectangle((int)p->pos.x, (int)p->pos.y, 2, 2, Fade(FOAM, 0.2f + 0.8f * p->life));
        }
    }
}

/* Speedboat pointing right; anchor is the stern tow point. */
static void draw_boat(app_game_point_t at, uint32_t tick)
{
    const float x = at.x, y = at.y;
    const float bob = (tick / 6U) % 2U ? 1.0f : 0.0f;
    DrawEllipse((int)x + 18, (int)(y + 9), 26.0f, 5.0f, Fade(FOAM, 0.55f));
    DrawRectangle((int)x, (int)(y - 6 + bob), 30, 12, HULL);
    tri((Vector2){x + 30, y - 6 + bob}, (Vector2){x + 46, y + 2 + bob}, (Vector2){x + 30, y + 6 + bob}, HULL);
    DrawRectangle((int)x, (int)(y + 1 + bob), 34, 3, HULL_STRIPE);
    tri((Vector2){x + 18, y - 6 + bob}, (Vector2){x + 28, y - 6 + bob}, (Vector2){x + 18, y - 14 + bob}, GLASS);
    DrawCircle((int)x + 10, (int)(y - 9 + bob), 4.0f, SUIT);
}

/* Height of the skier above the water, in pixels: an arc over the hop. */
static float hop_lift(const app_game_world_t *w)
{
    return w->hopping ? HOP_LIFT * sinf(3.14159265f * w->hop) : 0.0f;
}

/* Skier leaning back on skis; anchor is the hands holding the handle. During a
 * hop the body is lifted and a shadow stays on the water, shrinking with height. */
static void draw_skier(app_game_point_t at, float lift, uint32_t tick)
{
    const int x = (int)at.x, water = (int)at.y;
    const int sway = (tick / 4U) % 2U ? 1 : 0;
    if (lift > 0.5f) {
        const float k = 1.0f - 0.4f * lift / HOP_LIFT;
        DrawEllipse(x + 1, water + 12, 12.0f * k, 3.0f * k, Fade(WATER_SHADE, 0.55f));
    } else {
        DrawEllipse(x + 2, water + 12, 14.0f, 3.0f, Fade(FOAM, 0.7f));
    }
    const int y = water - (int)lift;
    DrawRectangle(x - 10, y + 10 + sway, 22, 2, SKI);
    DrawLineEx((Vector2){(float)x - 4, (float)y + 10}, (Vector2){(float)x - 2, (float)y + 2}, 3.0f, SKI);
    DrawLineEx((Vector2){(float)x - 2, (float)y + 2}, (Vector2){(float)x - 6, (float)y - 8}, 4.0f, SUIT);
    DrawLine(x - 5, y - 5, x, y, SKIN);
    DrawCircle(x - 7, y - 12, 3.5f, SKIN);
}

static void draw_item(const app_game_item_t *item, uint32_t tick)
{
    const float x = item->pos.x, y = item->pos.y;
    switch (item->kind) {
    case APP_GAME_ITEM_BUOY:
        DrawEllipse((int)x, (int)y + 2, 9.0f, 3.0f, Fade(FOAM, 0.6f));
        DrawRectangle((int)x - 1, (int)y - 22, 3, 22, HULL_STRIPE);
        DrawRectangle((int)x - 1, (int)y - 16, 3, 5, BUOY);
        DrawCircle((int)x, (int)y - 2, 6.0f, BUOY);
        DrawRectangle((int)x - 6, (int)y - 3, 12, 2, HULL_STRIPE);
        break;
    case APP_GAME_ITEM_ROCK:
        DrawEllipse((int)x, (int)y + 2, 14.0f, 4.0f, Fade(FOAM, 0.6f));
        DrawEllipse((int)x - 3, (int)y - 4, 9.0f, 8.0f, ROCK_DARK);
        DrawEllipse((int)x + 5, (int)y - 2, 7.0f, 5.0f, ROCK_LIGHT);
        DrawEllipse((int)x - 5, (int)y - 10, 5.0f, 2.0f, MOSS);
        break;
    case APP_GAME_ITEM_FIN:
    default: {
        const float wobble = (tick / 5U) % 2U ? 1.0f : 0.0f;
        DrawLine((int)x + 6, (int)y + 1, (int)x + 26, (int)y + 1, Fade(FOAM, 0.8f));
        DrawEllipse((int)x, (int)y + 1, 14.0f, 3.0f, Fade(FOAM, 0.6f));
        tri((Vector2){x - 8, y}, (Vector2){x + 2 - wobble, y - 16}, (Vector2){x + 9, y}, FIN);
        break;
    }
    }
}

/* Painter's order: anything lower on screen is closer and drawn later. */
static int collect_drawables(const app_game_world_t *w, drawable_t *out)
{
    int count = 0;
    for (int i = 0; i < APP_GAME_MAX_ITEMS; ++i) {
        if (w->items[i].alive) {
            out[count++] = (drawable_t){w->items[i].pos.y, DRAW_ITEM, &w->items[i]};
        }
    }
    out[count++] = (drawable_t){w->boat.y + 4.0f, DRAW_BOAT, NULL};
    if (w->skier_visible) {
        /* In the air the skier passes over whatever is below. */
        const float hop_in_front = w->hopping ? (float)APP_GAME_LANES * w->lane_height : 0.0f;
        out[count++] = (drawable_t){w->skier.y + 10.0f + hop_in_front, DRAW_SKIER, NULL};
    }
    for (int i = 1; i < count; ++i) {
        const drawable_t key = out[i];
        int j = i - 1;
        while (j >= 0 && out[j].y > key.y) {
            out[j + 1] = out[j];
            --j;
        }
        out[j + 1] = key;
    }
    return count;
}

static Color player_color(int player)
{
    return player == 2 ? P2_COLOR : P1_COLOR;
}

static void draw_tag(int player, int x, int y)
{
    const char *text = player == 2 ? "P2" : "P1";
    const int w = MeasureText(text, 10) + 8;
    DrawRectangleRounded((Rectangle){(float)(x - w / 2), (float)y, (float)w, 14.0f}, 0.5f, 6, Fade(SKY_TOP, 0.75f));
    DrawText(text, x - w / 2 + 4, y + 2, 10, player_color(player));
}

/* In a two-player game, name who drives the boat and who hops the skier. */
static void draw_player_tags(const app_game_world_t *w)
{
    if (!w->pad_enabled || w->pad_slot[1] == APP_GAME_SLOT_EMPTY) {
        return;
    }
    if (w->steer_player) {
        draw_tag(w->steer_player, (int)w->boat.x + 16, (int)w->boat.y - 34);
    }
    if (w->hop_player && w->skier_visible) {
        draw_tag(w->hop_player, (int)w->skier.x - 6, (int)(w->skier.y - hop_lift(w)) - 36);
    }
}

static void draw_drawables(const app_game_world_t *w, const drawable_t *list, int count);

static void draw_actors(const app_game_world_t *w)
{
    drawable_t list[MAX_DRAWABLES];
    const int count = collect_drawables(w, list);
    if (w->skier_visible) {
        DrawLine((int)w->boat.x, (int)w->boat.y - 2, (int)w->skier.x, (int)(w->skier.y - hop_lift(w)), ROPE);
    }
    draw_drawables(w, list, count);
    draw_player_tags(w);
}

static void draw_drawables(const app_game_world_t *w, const drawable_t *list, int count)
{
    for (int i = 0; i < count; ++i) {
        switch (list[i].kind) {
        case DRAW_ITEM: draw_item(list[i].item, w->tick); break;
        case DRAW_BOAT: draw_boat(w->boat, w->tick); break;
        case DRAW_SKIER: draw_skier(w->skier, hop_lift(w), w->tick); break;
        default: break;
        }
    }
}

static void draw_popups(const app_game_world_t *w)
{
    for (int i = 0; i < APP_GAME_MAX_POPUPS; ++i) {
        const app_game_popup_t *p = &w->popups[i];
        if (p->life > 0.0f) {
            const char *text = TextFormat("+%lu", (unsigned long)p->value);
            const int half = MeasureText(text, 20) / 2;
            const int x = (int)p->pos.x < HUD_INSET_X - 24 + half ? HUD_INSET_X - 24 + half : (int)p->pos.x;
            const int y = (int)(p->pos.y - POPUP_RISE * (1.0f - p->life));
            DrawText(text, x - half, y, 20, Fade(TEXT_ACCENT, 0.3f + 0.7f * p->life));
        }
    }
}

static bool any_player(const app_game_world_t *w)
{
    for (int i = 0; i < APP_GAME_PLAYERS; ++i) {
        if (w->pad_slot[i] != APP_GAME_SLOT_EMPTY) {
            return true;
        }
    }
    return false;
}

/* Green when connected, blinking while reconnecting, an empty ring when free. */
static void draw_slot_dot(const app_game_world_t *w, int slot, int x, int y, float r)
{
    switch (w->pad_slot[slot]) {
    case APP_GAME_SLOT_CONNECTED:
        DrawCircle(x, y, r, PAD_ON);
        break;
    case APP_GAME_SLOT_RECONNECTING:
        DrawCircle(x, y, r, Fade(PAD_ON, (w->tick / 8U) % 2U ? 0.25f : 0.6f));
        break;
    case APP_GAME_SLOT_EMPTY:
    default:
        DrawCircleLines(x, y, r, Fade(TEXT_MAIN, 0.5f));
        break;
    }
}

/* Arc of a ring from `from` to `to` (fractions of a turn, clockwise from the
 * top), drawn as thick segments: the Lite renderer has no ring primitive. */
static void draw_arc(Vector2 c, float r, float from, float to, float thick, Color color)
{
    const int steps = 40;
    for (int i = 0; i < steps; ++i) {
        const float a0 = (float)i / (float)steps, a1 = (float)(i + 1) / (float)steps;
        if (a1 <= from || a0 >= to) {
            continue;
        }
        const float t0 = 6.2831853f * (a0 < from ? from : a0), t1 = 6.2831853f * (a1 > to ? to : a1);
        DrawLineEx((Vector2){c.x + r * sinf(t0), c.y - r * cosf(t0)},
                   (Vector2){c.x + r * sinf(t1), c.y - r * cosf(t1)}, thick, color);
    }
}

/* The A chip lights up when a hop is ready and turns green in the air; while
 * the cooldown runs a ring around it fills clockwise. */
static void draw_hop_control(const app_game_world_t *w)
{
    const Vector2 c = {(float)HOP_X, (float)HOP_Y};
    const bool ready = !w->hopping && w->hop_cooldown <= 0.0f;
    const float ring = HOP_R + 4.0f;
    draw_arc(c, ring, 0.0f, 1.0f, 3.0f, Fade(TEXT_MAIN, 0.2f));
    if (w->hopping) {
        draw_arc(c, ring, 0.0f, 1.0f, 3.0f, PAD_ON);
    } else if (!ready) {
        draw_arc(c, ring, 0.0f, 1.0f - w->hop_cooldown, 3.0f, TEXT_ACCENT);
    }
    DrawCircleV(c, HOP_R, w->hopping ? PAD_ON : (ready ? TEXT_ACCENT : Fade(TEXT_MAIN, 0.25f)));
    DrawText("A", HOP_X - MeasureText("A", 20) / 2, HOP_Y - 9, 20, ready || w->hopping ? SKY_TOP : TEXT_MAIN);
}

static void draw_hud(const app_game_world_t *w, int width)
{
    DrawRectangle(0, 0, width, HUD_HEIGHT, Fade(SKY_TOP, 0.85f));
    DrawText(TextFormat("SCORE %lu", (unsigned long)w->score), HUD_INSET_X, 20, 20, TEXT_MAIN);
    for (int i = 0; i < w->lives; ++i) {
        const int cx = APP_GAME_PAUSE_BUTTON_X - 18 - i * 22;
        DrawCircle(cx, 30, 8.0f, HULL_STRIPE);
        DrawCircle(cx, 30, 4.0f, SKY_TOP);
        DrawRectangle(cx - 2, 22, 4, 4, HULL);
        DrawRectangle(cx - 2, 34, 4, 4, HULL);
    }
    if (w->pad_enabled) {
        for (int i = 0; i < APP_GAME_PLAYERS; ++i) {
            draw_slot_dot(w, i, PAD_DOT_X + i * PAD_DOT_STEP, 24, 5.0f);
            DrawText(i ? "2" : "1", PAD_DOT_X + i * PAD_DOT_STEP - 2, 33, 10, player_color(i + 1));
        }
        if (any_player(w)) {
            draw_hop_control(w);
        }
    }
    /* Pause button: two bars in a rounded chip. */
    const Rectangle chip = {(float)APP_GAME_PAUSE_BUTTON_X, (float)APP_GAME_PAUSE_BUTTON_Y,
                            (float)APP_GAME_PAUSE_BUTTON_W, (float)APP_GAME_PAUSE_BUTTON_H};
    DrawRectangleRounded(chip, 0.4f, 8, Fade(TEXT_MAIN, w->paused ? 0.35f : 0.18f));
    const int bar_x = APP_GAME_PAUSE_BUTTON_X + APP_GAME_PAUSE_BUTTON_W / 2;
    const int bar_y = APP_GAME_PAUSE_BUTTON_Y + 11;
    DrawRectangle(bar_x - 9, bar_y, 6, 20, TEXT_MAIN);
    DrawRectangle(bar_x + 3, bar_y, 6, 20, TEXT_MAIN);
}

static void draw_button(int x, int y, int w, const char *label, Color fill, Color ink)
{
    const Rectangle r = {(float)x, (float)y, (float)w, (float)APP_GAME_MENU_BUTTON_H};
    DrawRectangleRounded(r, 0.5f, 8, fill);
    DrawText(label, x + (w - MeasureText(label, 20)) / 2, y + 12, 20, ink);
}

static void draw_menu_button(int y, const char *label, Color fill, Color ink)
{
    draw_button(APP_GAME_MENU_BUTTON_X, y, APP_GAME_MENU_BUTTON_W, label, fill, ink);
}

static const char *channel_label(const app_game_world_t *w)
{
    return TextFormat("CH %u", (unsigned)w->channel);
}

static void draw_slots(const app_game_world_t *w, int width);

static void draw_pause_menu(const app_game_world_t *w, int width, int height)
{
    DrawRectangle(0, HUD_HEIGHT, width, height - HUD_HEIGHT, SHADE);
    DrawRectangleRounded((Rectangle){100.0f, (float)PANEL_Y, 280.0f, (float)PANEL_H}, 0.15f, 8, Fade(SKY_TOP, 0.92f));
    text_centered("PAUSED", PANEL_Y + 14, 32, TEXT_MAIN, width);
    draw_menu_button(APP_GAME_MENU_RESUME_Y, "RESUME", TEXT_ACCENT, SKY_TOP);
    draw_menu_button(APP_GAME_MENU_TILT_Y, w->tilt_enabled ? "TILT: ON" : "TILT: OFF",
                     Fade(TEXT_MAIN, 0.25f), TEXT_MAIN);
    draw_button(APP_GAME_MENU_BUTTON_X, APP_GAME_MENU_PAD_Y, APP_GAME_MENU_PAD_W,
                w->pad_enabled ? "PAD: ON" : "PAD: OFF", Fade(TEXT_MAIN, 0.25f), TEXT_MAIN);
    draw_button(APP_GAME_MENU_CH_X, APP_GAME_MENU_PAD_Y, APP_GAME_MENU_CH_W, channel_label(w),
                Fade(TEXT_MAIN, 0.25f), TEXT_MAIN);
    draw_menu_button(APP_GAME_MENU_QUIT_Y, "QUIT TO MENU", Fade(HULL, 0.85f), TEXT_MAIN);
    draw_slots(w, width);
}

static void draw_toggle(int x, int w, const char *label, bool on)
{
    const Rectangle r = {(float)x, (float)APP_GAME_TILT_BUTTON_Y, (float)w, (float)APP_GAME_TILT_BUTTON_H};
    DrawRectangleRounded(r, 0.5f, 8, on ? TEXT_ACCENT : Fade(TEXT_MAIN, 0.25f));
    DrawText(label, x + (w - MeasureText(label, 20)) / 2, APP_GAME_TILT_BUTTON_Y + 8, 20, on ? SKY_TOP : TEXT_MAIN);
}

static const char *pad_status_text(const app_game_world_t *w)
{
    switch (w->pad_status) {
    case APP_GAME_PAD_NO_RADIO: return "Radio unavailable";
    case APP_GAME_PAD_STARTING: return TextFormat("Starting radio on CH %u...", (unsigned)w->channel);
    case APP_GAME_PAD_WAITING: return TextFormat("PAD CH %u", (unsigned)w->channel);
    case APP_GAME_PAD_OFF:
    default: return "";
    }
}

static const char *const ROLE_NAME[APP_GAME_PLAYERS] = {"BOAT", "HOP"};

static const char *slot_text(app_game_slot_status_t status, bool next)
{
    switch (status) {
    case APP_GAME_SLOT_CONNECTED: return "connected";
    case APP_GAME_SLOT_RECONNECTING: return "reconnecting...";
    case APP_GAME_SLOT_EMPTY:
    default: return next ? "press A to join" : "empty";
    }
}

/* The line under the slots: a confirmation right after a join, otherwise the
 * role the next A press claims and how to leave, taking turns. */
static const char *slots_hint(const app_game_world_t *w, int next)
{
    if (w->joined_player == 1) {
        return w->pad_slot[1] == APP_GAME_SLOT_EMPTY ? "P1 joined: steer, and A hops" : "P1 joined: you drive the boat";
    }
    if (w->joined_player == 2) {
        return "P2 joined: your A hops the skier";
    }
    const bool show_leave = next < 0 || (any_player(w) && (w->tick / 60U) % 2U == 1U);
    if (show_leave) {
        return "Hold SELECT for 1 s to leave";
    }
    return next == 0 ? "A on a joystick joins as P1" : "A on a 2nd joystick joins as P2";
}

/* Each slot as empty, connected or reconnecting, under the card or panel. */
static void draw_slots(const app_game_world_t *w, int width)
{
    if (!w->pad_enabled || w->pad_status != APP_GAME_PAD_WAITING) {
        return;
    }
    int next = -1;
    for (int i = APP_GAME_PLAYERS - 1; i >= 0; --i) {
        next = w->pad_slot[i] == APP_GAME_SLOT_EMPTY ? i : next;
    }
    DrawRectangleRounded((Rectangle){40.0f, (float)SLOTS_Y, (float)width - 80.0f, (float)SLOTS_H}, 0.25f, 8,
                         Fade(SKY_TOP, 0.92f));
    for (int i = 0; i < APP_GAME_PLAYERS; ++i) {
        const int x = 64 + i * 190;
        draw_slot_dot(w, i, x, SLOTS_Y + 16, 7.0f);
        DrawText(TextFormat("P%d %s", i + 1, ROLE_NAME[i]), x + 14, SLOTS_Y + 6, 20, player_color(i + 1));
        DrawText(slot_text(w->pad_slot[i], i == next), x + 14, SLOTS_Y + 28, 16, Fade(TEXT_MAIN, 0.85f));
    }
    text_centered(slots_hint(w, next), SLOTS_Y + 52, 16, w->joined_player ? PAD_ON : TEXT_MAIN, width);
}

static void draw_title_card(const app_game_world_t *w, int width, int height)
{
    DrawRectangle(0, 0, width, height, Fade(BLACK, 0.25f));
    DrawRectangleRounded((Rectangle){40.0f, (float)CARD_Y, (float)width - 80.0f, (float)CARD_H}, 0.2f, 8, Fade(SKY_TOP, 0.85f));
    const bool over = w->phase == APP_GAME_PHASE_OVER;
    text_centered(over ? "WIPEOUT!" : "WAKE RIDER", CARD_Y + 18, 48, over ? HULL : TEXT_ACCENT, width);
    if (over) {
        text_centered(TextFormat("SCORE %lu", (unsigned long)w->score), CARD_Y + 82, 24, TEXT_MAIN, width);
    } else {
        text_centered(w->tilt_enabled ? "Tilt or drag to steer." : "Drag to steer the boat.", CARD_Y + 80, 20, TEXT_MAIN, width);
        text_centered("Keep your skier clear!", CARD_Y + 106, 20, TEXT_MAIN, width);
    }
    if (w->best > 0) {
        text_centered(TextFormat("BEST %lu", (unsigned long)w->best), CARD_Y + 136, 20, TEXT_ACCENT, width);
    }
    draw_toggle(APP_GAME_TILT_BUTTON_X, APP_GAME_TILT_BUTTON_W, w->tilt_enabled ? "TILT: ON" : "TILT: OFF",
                w->tilt_enabled);
    draw_toggle(APP_GAME_PAD_BUTTON_X, APP_GAME_TILT_BUTTON_W, w->pad_enabled ? "PAD: ON" : "PAD: OFF",
                w->pad_enabled);
    draw_toggle(APP_GAME_CH_BUTTON_X, APP_GAME_CH_BUTTON_W, channel_label(w), false);
    if (w->pad_enabled) {
        text_centered(pad_status_text(w), CARD_Y + 208, 16, TEXT_MAIN, width);
    }
    if ((w->tick / 15U) % 2U == 0U) {
        const bool pad = w->pad_enabled && any_player(w);
        text_centered(over ? (pad ? "TAP OR A TO RIDE AGAIN" : "TAP TO RIDE AGAIN") : (pad ? "TAP OR A TO RIDE" : "TAP TO RIDE"),
                      CARD_Y + 244, 24, TEXT_MAIN, width);
    }
    draw_slots(w, width);
}

void game_view_draw(const app_game_world_t *w, int width, int height)
{
    if (!w) {
        return;
    }
    draw_sea(w, width, height);
    draw_spray(w);
    const bool card = w->phase == APP_GAME_PHASE_MENU || w->phase == APP_GAME_PHASE_OVER;
    if (!card || w->phase == APP_GAME_PHASE_OVER) {
        draw_actors(w);
        draw_popups(w);
    }
    if (card) {
        draw_title_card(w, width, height);
        return;
    }
    draw_hud(w, width);
    if (w->paused) {
        draw_pause_menu(w, width, height);
    }
}
