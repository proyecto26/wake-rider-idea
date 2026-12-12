# app_game

Owns the Wake Rider rules: phases, boat steering, the towed skier's rope physics,
lane scrolling, obstacle spawning and collisions, score, lives and spray effects.
It is pure C with no Engine, RTOS, display or other application dependency.
The private instance is defined only in `app_game.c`; `include/app_game.h` exports
an opaque handle, configuration values and a read-only world view for rendering.

```c
app_game_handle_t game = NULL;
const app_game_config_t config = {480, 480, 30, 0x57414B45U}; /* px, px, Hz, seed */
if (app_game_create(&config, &game) == APP_GAME_OK) {
    app_game_set_pointer(game, 240, 300, true);  /* press on the menu starts a run */
    app_game_update(game);                       /* one fixed tick */
    const app_game_world_t *world = app_game_world(game);
    (void)world;                                 /* draw from it, never write */
    app_game_destroy(&game);
}
```

The creator owns the handle and serializes every call on one loop. Config is
copied; the world pointer is borrowed and stays valid until destroy, but its
contents change on every mutating call. Calls are synchronous with no locks or
waits; only create/destroy use the allocator, and every pool (items, waves, spray)
is fixed size. Creation reports invalid arguments or allocation failure; NULL
behavior for other operations is documented in the public header.

Units: positions in pixels, speeds in pixels per second, timers in milliseconds
derived from `tick_hz`. Ticks wrap modulo 2^32. The RNG is xorshift32 seeded from
config, so identical seeds and inputs replay identically. The best score lives
only in memory.

Rules summary: six lanes of 64 px below an 88 px HUD band. Items scroll left at
90 + 22 x lane px/s, drawn from a weighted mix (3 buoys : 3 rocks : 1 fin).
Spawn gaps start at 500..1500 ms, shrink 10 ms every 10 items down to a 100 ms
floor, and grow 200 ms after each crash. Only the skier collides. Score grows by
lane + 1 per tick while playing.
