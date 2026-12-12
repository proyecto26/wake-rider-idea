# app_pad_rx

Receives the controller state broadcast by the
[Virtual Joystick](https://github.com/proyecto26/virtual-joystick-idea) Idea
(packet v1, ESP-NOW, Wi-Fi channel 1) and hands the latest sample to the game loop.

```c
pad_rx_set_enabled(true);            /* from the PAD setting, on the game loop */
pad_rx_state_t pad = pad_rx_read();  /* once per tick */
if (pad.status == PAD_RX_CONNECTED && (pad.pressed & PAD_RX_BUTTON_A)) { /* ... */ }
```

- **Threads.** `pad_rx_set_enabled` and `pad_rx_read` run on the game loop and
  never block. The first enable starts the radio in a one-shot low-priority task;
  the ESP-NOW receive callback runs in the Wi-Fi task. Shared state is guarded by
  a spinlock.
- **Radio ownership.** Follows the BSP's `mosaico_peer_link`: NVS, netif, the
  default event loop and Wi-Fi are borrowed when they already exist, and only
  what this component created is released if a later step fails. NVS is never
  erased. Turning PAD off ignores packets; the radio stays up until reboot.
- **Packets.** `pad_packet.c` is vendored from the Virtual Joystick (MIT). The
  receiver follows the first sender it hears; another one may take over after 3 s
  of silence. Sequence numbers are compared modulo 2^16, duplicates and late
  packets are dropped, and after 500 ms of silence any sequence is accepted, so a
  restarted joystick reconnects.
- **Buttons.** `buttons` is the held state; `pressed` collects presses since the
  previous read, so a press that starts and ends between two ticks still counts.
- **Status.** CONNECTED while packets are younger than 250 ms, then WAITING.
- **Host.** `pad_rx_host.c` is the simulator stand-in: enabled means waiting.

`tests/pad_packet_test.c` checks the decoder against the Virtual Joystick README
example and its rejection paths.
