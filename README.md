# Wake Rider

An original arcade game for ESP-Mosaico: tilt the board or drag on the screen to steer a speedboat
and keep the water-skier it tows clear of buoys, rocks and fins drifting in across
six lanes. Lower lanes flow faster and score more. Three lives; hovering without
steering for 1.5 s sends a hazard straight at the skier. All art is drawn with
vector primitives at runtime, so the game ships no texture or font assets.

Tilt uses the board's BMI270 accelerometer (50 Hz, in g). The pose held when a
run starts counts as level; about 20 degrees reaches full speed, and a held finger
always overrides tilt. The menu's TILT button turns it on or off (on by default).
If an axis feels reversed, flip `TILT_SIGN_X` or `TILT_SIGN_Y` in `app_game.c`.
`tests/tilt_steer.json` replays the toggle and tilt in each direction.

The pause button at the top right of the HUD opens a menu: RESUME (re-levels tilt
to the current grip), TILT ON/OFF and QUIT TO MENU. Menu taps never steer the boat.
`tests/pause_menu.json` replays the whole pause flow.

Phases: menu -> intro (boat tows the skier in) -> play -> crash (boat speeds off)
-> intro again, or game over after the last life. Tap to start or ride again.
The obstacle RNG uses a fixed seed, so replays are deterministic.

A recorded scenario exercises the full loop:

```sh
python mosaico.py game sim --project projects/wake_rider --headless --frames 2400 \
    --scenario projects/wake_rider/tests/steer_and_crash.json
```

From the workspace root:

```sh
python mosaico.py game sim --project projects/wake_rider
python mosaico.py game sim --project projects/wake_rider --headless --frames 120
python mosaico.py game build --project projects/wake_rider
python mosaico.py iris system-update --project projects/wake_rider
```

Run `python mosaico.py recover` before first installation on a blank or unverified
device. New applications, changed layouts or external resources use
`iris system-update`. The immutable Vibe Mode partitions and OTA routing are
already configured; the engine starts Iris and accepts the image after its first
frame. USB High-Speed remains owned by Iris. Physical input/display behavior
still requires device validation after Host checks.

To add an Iris UART link, run from the generated project directory with ESP-IDF
activated:

```sh
idf.py -B build-uart -D SDKCONFIG_DEFAULTS=sdkconfig.uart.defaults build
```

For USB Serial/JTAG, replace `uart` with `usj` in the build directory and overlay
filename. The game CMake helper loads its base defaults before the selected
overlay. These optional overlays retain the default transports. UART uses the
UART0 console pins at 115200 baud. Separate build directories keep each generated
`sdkconfig` independent; changing defaults does not override an existing config.

- `components/app_game`: pure C state and gameplay rules, no graphics dependency.
- `components/app_game_runtime`: Engine input/lifecycle adapter and JSON;
  `game_view.c` draws a frame from the model's read-only world view.
- `components/app_game_runtime/private/game_config.h`: identity, pixel dimensions
  and tick frequency; never included by another component.
- `main/game_entry.c`: selects the adapter for the unchanged Engine module ABI.
- `game.sim.json`: explicit list of the same sources used by the Host module.

Dependencies flow `main -> app_game_runtime -> app_game`, with the Engine as a
platform dependency of the runtime. The model never depends on its caller or on
rendering. Public headers live under each component's `include/`; internal state
and configuration stay private. Component READMEs document contracts and usage.

Keep new application components cohesive and prefixed `app_`; keep dependencies
acyclic and entry points limited to composition/startup. Exchange handles and
value snapshots, never extern business globals or private structures. Keep public
API comments within three lines; put detailed contracts in the component README
and document units/ranges beside fields. Add an
abstraction only when a concrete independent responsibility requires it.
Third-party code retains upstream names. Pins and workspace overrides live in
`main/idf_component.yml` and the root CMake configuration. Apply local patches in
a dedicated dependency checkout selected by `override_path`; never edit
`managed_components/` in place. The prefix hook checks naming;
code review and behavior tests establish architectural and API correctness.

Git, editor and hook entry files stay at the root; format rules, project policy
and hook setup instructions live in `tools/quality/`.

Host state exposes `phase`, `paused`, `tick`, `score`, `best`, `lives`, `items`,
`skier_visible`, boat/skier positions and `state_hash` for automation. Any pointer
track steers (single-touch game). Pause/resume/reset are wired for Host controls and
replay; there are no gameplay keyboard bindings.

Host needs a C compiler and Pillow, and uses the same C renderer as firmware.
Firmware needs the pinned workspace ESP-IDF and initialized BSP and utils.
The CLI downloads the pinned Engine tools and Registry runtime on demand, and
prepares missing Board Manager code before compiling; no manual `idf.py bmgr`
step is needed. Existing product Board configurations are checked and preserved.
Before using any other Raylib API, check the engine's supported public headers.
