// SPDX-License-Identifier: Apache-2.0
#pragma once

#define GAME_NAME "wake_rider"
#define GAME_TITLE "Wake Rider"
/* Fixed RNG seed so Host replays and device runs share obstacle patterns. */
#define GAME_SEED 0x57414B45U
/* Viewport dimensions in pixels; fixed update frequency in Hz. */
enum { GAME_WIDTH = 480, GAME_HEIGHT = 480, GAME_TICK_HZ = 30 };
enum { GAME_ACTION_PAUSE = 3, GAME_ACTION_RESET = 4 };
