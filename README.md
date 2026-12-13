# Wake Rider

[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
[![ESP-Mosaico](https://img.shields.io/badge/ESP--Mosaico-Idea-blueviolet)](https://mosaico.ai)
[![Raylib Lite](https://img.shields.io/badge/Raylib_Lite-0.1.1-blue)](https://components.espressif.com/components/espressif2022/raylib-lite-engine)
[![ESP-IDF](https://img.shields.io/badge/ESP--IDF-6.2-red)](https://github.com/espressif/esp-idf)
[![Language: C](https://img.shields.io/badge/Language-C11-brightgreen)](#project-structure)

<p align="center">
  <img src="docs/wake_rider.gif" alt="Wake Rider gameplay: a speedboat tows a water-skier between buoys and rocks" width="360">
</p>

**A water-ski arcade game for the ESP-Mosaico.** Steer a speedboat that tows a water-skier across six scrolling lanes, and keep the skier clear of buoys, rocks and shark fins. Drag with a finger or tilt the board. The lower lanes flow faster and score more, and three hits end the run.

Everything is drawn with vector primitives at runtime, so the game ships no texture or font assets. Rules and drawing are plain C shared by the device firmware and the Host simulator.

---

## Quick Start

### Requirements

- An [ESP-Mosaico](https://mosaico.ai) board with Vibe Mode installed.
- The esp-mosaico-vibe workspace with its utils and BSP submodules and ESP-IDF at the workspace's pinned commit. The project's CMake and quality hooks reference the workspace by relative path, so it has to live at `projects/wake_rider`.
- A host C compiler and Pillow for the simulator.

### Install

From the workspace root:

```bash
git clone https://github.com/proyecto26/wake-rider-idea.git projects/wake_rider

# Play it in the browser simulator
python mosaico.py game sim --project projects/wake_rider

# Build the System Update bundle and install it on the board
python mosaico.py game build --project projects/wake_rider --target iris
cd projects/wake_rider
python ../../mosaico.py iris system-update --bundle <path printed by the build>
```

On a blank or unverified board run `python mosaico.py recover` first.

---

## How to Play

| Action | Control |
|:-------|:--------|
| Start a run | Tap **TAP TO RIDE** |
| Steer | Hold a finger on the water (the boat follows just above it), or tilt the board |
| Turn tilt on or off | **TILT** button on the title screen or in the pause menu |
| Use a joystick | **PAD** button on the title screen or in the pause menu |
| Pick the joystick channel | **CH** button next to **PAD**: each tap goes 1, 6, 11, then back to 1 |
| Pause | Pause button at the top right |
| Resume | **RESUME**, which also re-levels tilt to how you hold the board |

The angle you hold the board at when a run starts counts as level, and about 20° of tilt reaches full speed. A finger on the screen always overrides tilt.

### Virtual Joystick

Run the [Virtual Joystick](https://github.com/proyecto26/virtual-joystick-idea) Idea on a second ESP-Mosaico and turn **PAD** on. Press **A** on the joystick while the title screen, the pause menu or the game over card is showing to join as P1; that press only joins. The title screen shows the link status and a dot next to the life rings turns green while P1 is connected. The stick moves the boat in both directions, **A** starts a run or resumes, **A** during a run makes the skier hop, and **START** pauses or resumes. A finger wins over the joystick, and the joystick wins over tilt. The radio only starts when PAD is first turned on.

Set the joystick and the game to the same channel with **CH** on each of them. It starts on 1 and is kept until the board restarts. Different tables use different channels (1, 6 or 11) to avoid hearing each other's joysticks; players of one game share a channel. With PAD on, the title screen shows the channel in use under the buttons, for example **PAD CH 6**. Changing it doesn't free a slot: a joystick left on the old channel goes silent and gets its slot back if it moves to the new channel within 10 s.

### Two joysticks

Two people can share a run: P1 drives the boat and P2 helps the skier hop.

1. Turn **PAD** on. Under the title card each slot shows as empty, connected or reconnecting, and the line below says which role the next **A** press claims.
2. P1 presses **A** to join as the driver, then P2 presses **A** on a second joystick to join as the skier. The card confirms each join. Those presses only join; a third joystick is ignored.
3. **A** from either joystick starts the run. P1's stick steers the boat and P2's **A** makes the skier hop. P1's **A** doesn't hop and P2's stick doesn't steer.
4. **START** from either joystick, or the pause button, pauses and resumes. **A** from either joystick also resumes, and that press doesn't hop.

During a run a **P1** tag rides on the boat and a **P2** tag on the skier, and two dots in the top bar show each joystick's link. If one player's joystick is silent for more than 1 s, the other player takes over that role until it comes back: P1's **A** hops while P2 is gone, and P2's stick steers while P1 is gone. Playing alone, P1 does both.

A joystick that goes silent keeps its slot for 10 s, so it can reboot and carry on. Holding **SELECT** for 1 s on the title screen, the pause menu or the game over card leaves the slot.

The receiver in `components/pad_rx/` and the packet decoder in `components/app_pad/` are copied unchanged from virtual-joystick-idea at commit [`f66750a`](https://github.com/proyecto26/virtual-joystick-idea/commit/f66750a), the first with the channel setting (`pad_rx_set_channel`). It moves to tag `v0.3.0` once that release is tagged. `components/pad_rx/pad_rx.sha256` records the copied files and the tests check it.

### Rules

- Only the skier collides. Buoys, rocks and fins drift in from the right, faster in the lower lanes.
- Each tick scores the skier's lane number, so riding low scores more.
- Cruising without steering for 1.5 s sends a hazard straight at the skier.
- With a joystick, **A** makes the skier hop for 0.5 s, then the hop needs 3 s to recharge. Buoys and fins pass under a hopping skier and score 150 each; rocks still hit. The **A** chip in the top bar is yellow when a hop is ready, green in the air, and a ring around it fills during the recharge. The press that starts a run or resumes never also hops.
- Three hits end the run. The best score is kept until the board restarts.

---

## Tests

```bash
# From the workspace root, with the Python environment used for mosaico.py
python3 projects/wake_rider/tests/run_tests.py          # everything
python3 projects/wake_rider/tests/run_tests.py --unit   # unit tests and the receiver manifest only
```

- `tests/model_test.c`: rules, a full run to game over, joystick mapping and priorities, the CH button, pausing in every phase, the hop (buoys and fins cleared, rocks still hit, cooldown, bonus once), the two-player roles and their handover, START from both players in one tick, and presses that start or resume without hopping.
- `tests/pad_rx_test.c`: the vendored receiver core for the cases the game relies on (joining, the consumed join press, capacity, reconnecting). The receiver's full suite lives in virtual-joystick-idea.
- `tests/pad_packet_test.c`: the packet decoder against the Virtual Joystick README example and its rejection paths.
- `components/pad_rx/pad_rx.sha256`: the vendored receiver files must match it.
- `tests/*.json`: simulator replays with checkpoints. A replay with `pad_rx_script` also replays joystick packets from `tests/pad_rx_scripts/` (format in `components/pad_rx/README.md`). `two_players.json` has two joysticks join while a third is ignored, P2 hop a buoy, P2 reboot and get its slot back, and P2 steer while P1 is silent. `channel_button.json` cycles CH on the title screen and in the pause menu.

To watch one replay:

```bash
python mosaico.py game sim --project projects/wake_rider --headless --frames 2400 \
    --scenario projects/wake_rider/tests/steer_and_crash.json
PAD_RX_SCRIPT=projects/wake_rider/tests/pad_rx_scripts/solo.txt \
    python mosaico.py game sim --project projects/wake_rider --headless --frames 200 \
    --scenario projects/wake_rider/tests/joystick_solo.json
```

The RNG uses a fixed seed, so the same inputs always produce the same run.

---

## Project Structure

```
wake_rider/
├── components/
│   ├── app_game/                  # Rules: pure C, no Engine or display dependency
│   │   ├── include/app_game.h     # Public API and read-only world view
│   │   └── app_game.c
│   ├── app_game_runtime/          # Engine adapter: input, IMU, joystick, state JSON
│   │   ├── app_game_runtime.c
│   │   └── game_view.c            # Vector drawing of the sea, boat, skier and menus
│   ├── pad_rx/                    # Virtual Joystick receiver, two slots (vendored, see pad_rx.sha256)
│   └── app_pad/                   # Virtual Joystick packet decoder (vendored with pad_rx)
├── main/game_entry.c              # Selects the game module for the Engine
├── tests/                         # Unit tests, simulator replays, packet scripts and run_tests.py
├── docs/wake_rider.gif
├── game.sim.json                  # Sources shared by the Host simulator and firmware
├── LICENSE
└── README.md
```

---

## 💜 Sponsors

This project is free and open source. Sponsors help keep it maintained and growing.

[**Become a Sponsor**](https://github.com/sponsors/proyecto26) | [Sponsorship Program](https://proyecto26.com/sponsors/)

## 🤝 Contribution

When contributing to this repository, please first discuss the change you wish to make via issue,
email, or any other method with the owners of this repository before making a change.

Contributions are what make the open-source community such an amazing place to learn, inspire, and create. Any contributions you make are **greatly appreciated** ❤️.

You can learn more about how you can contribute to this project in the [contribution guide](https://github.com/proyecto26/.github/blob/master/CONTRIBUTING.md).

## ⚖️ License

This repository is available under the [MIT License](./LICENSE). Files generated from the ESP-Mosaico game template keep their `SPDX-License-Identifier: Apache-2.0` headers.

## Happy vibe coding 💯

Made with ❤️ by [Proyecto 26](https://proyecto26.com) - Changing the world with small contributions.

One hand can accomplish great things, but many can take you into space and beyond! 🌌

Together we do more, together we are more ❤️ <img width="150px" src="https://avatars0.githubusercontent.com/u/28855608?s=200&v=4" align="right">
