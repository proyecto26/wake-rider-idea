# app_pad_rx

Receives the controller state broadcast by the
[Virtual Joystick](https://github.com/proyecto26/virtual-joystick-idea) Idea and
hands the latest sample to the game loop.

```c
pad_rx_set_enabled(true);            /* from the PAD setting, on the game loop */
pad_rx_state_t pad = pad_rx_read();  /* once per tick */
if (pad.status == PAD_RX_CONNECTED && (pad.buttons & PAD_RX_BUTTON_A)) { /* ... */ }
```

It is a process-wide singleton because a chip has one radio. `pad_rx_set_enabled`
and `pad_rx_read` are called from the game loop only and never block.
`pad_rx_host.c` is the Host simulator stand-in: enabled means waiting, forever.
