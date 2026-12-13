// SPDX-License-Identifier: MIT
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Opaque Wake Rider model owned by one loop; no concurrent or ISR access.
 * Lifecycle and timing contracts: ../README.md. */
typedef struct app_game *app_game_handle_t;

typedef enum {
    APP_GAME_OK = 0,
    APP_GAME_INVALID_ARGUMENT,
    APP_GAME_NO_MEMORY,
} app_game_err_t;

typedef struct {
    uint16_t width;    /**< Viewport width in pixels, 1..65535. */
    uint16_t height;   /**< Viewport height in pixels, 1..65535. */
    uint16_t tick_hz;  /**< Fixed update rate in Hz, 1..240. */
    uint32_t seed;     /**< Non-zero RNG seed; identical seeds replay identically. */
} app_game_config_t;

/** Game phases. MENU and OVER wait for a tap; INTRO and CRASH are scripted. */
typedef enum {
    APP_GAME_PHASE_MENU = 0,
    APP_GAME_PHASE_INTRO,   /**< Boat tows the skier in from the left. */
    APP_GAME_PHASE_PLAY,
    APP_GAME_PHASE_CRASH,   /**< Skier lost; boat speeds off, then INTRO. */
    APP_GAME_PHASE_OVER,
} app_game_phase_t;

typedef enum {
    APP_GAME_ITEM_BUOY = 0,
    APP_GAME_ITEM_ROCK,
    APP_GAME_ITEM_FIN,
} app_game_item_kind_t;

/** Sizes of the fixed pools exposed in app_game_world_t. */
enum {
    APP_GAME_LANES = 6,
    APP_GAME_MAX_ITEMS = 24,
    APP_GAME_WAVES_PER_LANE = 6,
    APP_GAME_MAX_SPRAY = 48,
    APP_GAME_MAX_POPUPS = 4,
};

/** The skier's hop: HOP_AIR_MS in the air, then HOP_COOLDOWN_MS before the
 * next one. Buoys and fins pass under a hopping skier and score HOP_BONUS
 * once each; rocks still hit. */
enum {
    APP_GAME_HOP_AIR_MS = 500,
    APP_GAME_HOP_COOLDOWN_MS = 3000,
    APP_GAME_HOP_BONUS = 150,
};

/** Title-card TILT, PAD and CH buttons, in pixels; shared by the model and the view. */
enum {
    APP_GAME_TILT_BUTTON_X = 56,
    APP_GAME_TILT_BUTTON_Y = 254,
    APP_GAME_TILT_BUTTON_W = 134,
    APP_GAME_TILT_BUTTON_H = 36,
    APP_GAME_PAD_BUTTON_X = 200,      /**< Same row and size as the tilt toggle. */
    APP_GAME_CH_BUTTON_X = 344,       /**< Same row, narrower. */
    APP_GAME_CH_BUTTON_W = 80,
};

/** In-game pause button (top-right of the HUD) and pause-menu buttons, in pixels. */
enum {
    APP_GAME_PAUSE_BUTTON_X = 364,
    APP_GAME_PAUSE_BUTTON_Y = 8,
    APP_GAME_PAUSE_BUTTON_W = 52,
    APP_GAME_PAUSE_BUTTON_H = 42,
    APP_GAME_MENU_BUTTON_X = 130,
    APP_GAME_MENU_BUTTON_W = 220,
    APP_GAME_MENU_BUTTON_H = 44,
    APP_GAME_MENU_RESUME_Y = 150,
    APP_GAME_MENU_TILT_Y = 208,
    APP_GAME_MENU_PAD_Y = 266,
    APP_GAME_MENU_PAD_W = 142,        /**< PAD shares its row with CH. */
    APP_GAME_MENU_CH_X = 280,
    APP_GAME_MENU_CH_W = 70,
    APP_GAME_MENU_QUIT_Y = 324,
};

/** Wi-Fi channels the CH button cycles through, the same as the joystick's. */
enum {
    APP_GAME_DEFAULT_CHANNEL = 1,     /**< 1, then 6, then 11, then 1 again. */
};

/** Radio state of the joystick receiver (the Virtual Joystick Idea). */
typedef enum {
    APP_GAME_PAD_OFF = 0,     /**< PAD setting off; the radio is not listening. */
    APP_GAME_PAD_STARTING,    /**< The radio is coming up. */
    APP_GAME_PAD_WAITING,     /**< Listening; the slots report what is heard. */
    APP_GAME_PAD_NO_RADIO,    /**< The radio failed to start. */
} app_game_pad_status_t;

/** One player slot of the receiver. Slot 0 is P1, slot 1 is P2. */
typedef enum {
    APP_GAME_SLOT_EMPTY = 0,      /**< Nobody joined this slot. */
    APP_GAME_SLOT_CONNECTED,      /**< Its joystick's packets are arriving. */
    APP_GAME_SLOT_RECONNECTING,   /**< Its joystick went silent; the slot waits for it. */
} app_game_slot_status_t;

enum {
    APP_GAME_PLAYERS = 2,
    APP_GAME_HANDOVER_MS = 1000,  /**< A role passes to the other player after this much silence. */
    APP_GAME_JOIN_NOTICE_MS = 2500,
};

/** One player's sample for this tick, already decoded by the caller. */
typedef struct {
    app_game_slot_status_t status;
    float x;                  /**< Stick X, -1..1, right positive; 0 unless connected. */
    float y;                  /**< Stick Y, -1..1, up positive (screen y is inverted). */
    bool a_pressed;           /**< A went down since the last tick, even if already released. */
    bool start_pressed;       /**< Same for START. */
} app_game_pad_t;

/** Every slot, read once per tick. */
typedef struct {
    app_game_pad_status_t radio;
    app_game_pad_t slot[APP_GAME_PLAYERS];
} app_game_pads_t;

typedef struct {
    float x;      /**< Pixels; anchor is the waterline contact point. */
    float y;
} app_game_point_t;

typedef struct {
    app_game_point_t pos;
    float speed;                /**< Leftward speed in pixels per second. */
    app_game_item_kind_t kind;
    bool alive;
    bool cleared;               /**< Hopped over: it can't hit or score again. */
} app_game_item_t;

typedef struct {
    app_game_point_t pos;
    float vx, vy;               /**< Pixels per second. */
    float life;                 /**< Remaining fraction 0..1; 0 means free. */
} app_game_spray_t;

/** Score popup over a hopped hazard. */
typedef struct {
    app_game_point_t pos;       /**< Where the hazard was cleared. */
    uint32_t value;             /**< Points scored. */
    float life;                 /**< Remaining fraction 0..1; 0 means free. */
} app_game_popup_t;

/** Read-only world view for rendering; valid until the next mutating call. */
typedef struct {
    app_game_phase_t phase;
    uint32_t tick;              /**< Update count, wraps modulo 2^32. */
    uint32_t score;
    uint32_t best;              /**< Best score since creation (not persisted). */
    uint8_t lives;              /**< Remaining lives, 0..3. */
    bool paused;
    bool skier_visible;
    bool tilt_enabled;          /**< Tilt steers when no finger or controller is used. */
    bool pad_enabled;           /**< PAD setting: listen for an external controller. */
    uint8_t channel;            /**< CH setting: Wi-Fi channel 1, 6 or 11, kept until restart. */
    app_game_pad_status_t pad_status;   /**< Radio state. */
    app_game_slot_status_t pad_slot[APP_GAME_PLAYERS];  /**< P1, P2. */
    uint8_t steer_player;       /**< Player whose stick steers now: 1, 2, or 0 for none. */
    uint8_t hop_player;         /**< Player whose A hops now: 1, 2, or 0 for none. */
    uint8_t joined_player;      /**< Player who just joined, shown while join_notice > 0; else 0. */
    float join_notice;          /**< 1 when a player joins, falling to 0 over APP_GAME_JOIN_NOTICE_MS. */
    app_game_point_t boat;      /**< Boat stern tow point. */
    app_game_point_t skier;     /**< Skier hands (rope end), on the water. */
    bool hopping;               /**< The skier is in the air. */
    float hop;                  /**< Progress through the hop while hopping, 0..1. */
    float hop_cooldown;         /**< 1 just after landing, falling to 0 when a hop is ready. */
    uint32_t hops_cleared;      /**< Hazards hopped over this run. */
    float water_top;            /**< First lane's top edge in pixels. */
    float lane_height;          /**< Lane height in pixels. */
    app_game_item_t items[APP_GAME_MAX_ITEMS];
    app_game_point_t waves[APP_GAME_LANES][APP_GAME_WAVES_PER_LANE];
    app_game_spray_t spray[APP_GAME_MAX_SPRAY];
    app_game_popup_t popups[APP_GAME_MAX_POPUPS];
} app_game_world_t;

/** Copy config and create a caller-owned model; arguments must be non-NULL.
 * Width/height/tick_hz must be positive; clears *out_handle on failure.
 * Returns APP_GAME_OK, APP_GAME_INVALID_ARGUMENT or APP_GAME_NO_MEMORY. */
app_game_err_t app_game_create(const app_game_config_t *config, app_game_handle_t *out_handle);

/** Free the model and clear the handle. NULL pointer/handle is a no-op. */
void app_game_destroy(app_game_handle_t *handle);

/** Return to the menu, keeping the best score. NULL is a no-op. */
void app_game_reset(app_game_handle_t handle);
/** Change pause state. NULL is a no-op. Pausing freezes the world. */
void app_game_set_paused(app_game_handle_t handle, bool paused);
/** Report the primary pointer in pixels (clamped to viewport). Presses start a
 * run from the menu, open the pause menu from the HUD button and pick pause-menu
 * entries; otherwise a held pointer steers the boat. NULL handle is a no-op. */
void app_game_set_pointer(app_game_handle_t handle, int32_t x, int32_t y, bool pressed);
/** Report the latest accelerometer sample in g (screen-aligned x right, y down
 * after the board's mapping). The neutral pose is captured when a run starts.
 * NULL handle is a no-op. */
void app_game_set_tilt(app_game_handle_t handle, float x_g, float y_g);
/** Enable or disable tilt steering; the title and pause menus also toggle it. */
void app_game_set_tilt_enabled(app_game_handle_t handle, bool enabled);
/** Report every joystick slot once per tick, before app_game_update() and also
 * while paused. Ignored while PAD is off. Roles: P1's stick steers the boat (a
 * finger still wins, and a joystick beats tilt) and P2's A makes the skier
 * hop. With only P1, or once P2 has been silent for APP_GAME_HANDOVER_MS,
 * P1's A hops; once P1 has been silent that long, P2's stick steers. A slot
 * that doesn't steer never touches the steering. Shared buttons: A from any
 * player starts a run on a card or resumes from pause, START from any player
 * pauses or resumes, at most once per tick. Presses are resolved against the
 * phase at the start of the tick, so a press that starts or resumes never
 * also hops. NULL handle or pads is a no-op. */
void app_game_set_pads(app_game_handle_t handle, const app_game_pads_t *pads);
/** True while the receiver should let joysticks join: the title, the pause
 * menu and the game over card. NULL world returns false. */
bool app_game_join_open(const app_game_world_t *world);
/** Turn the PAD setting on or off; the title and pause menus also toggle it. */
void app_game_set_pad_enabled(app_game_handle_t handle, bool enabled);
/** Move the CH setting to the next channel: 1, 6, 11, then 1 again. The CH
 * button on the title and pause menus does the same. NULL is a no-op. */
void app_game_next_channel(app_game_handle_t handle);
/** Advance one fixed tick unless paused. NULL is a no-op; no rendering. */
void app_game_update(app_game_handle_t handle);
/** Borrow the world for drawing or inspection; NULL handle returns NULL. */
const app_game_world_t *app_game_world(app_game_handle_t handle);

#ifdef __cplusplus
}
#endif
