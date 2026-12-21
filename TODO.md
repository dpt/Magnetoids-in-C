# TODO

What the port and the documents still lack.

## Port

- Joysticks. The host has no Joystick module, so `XJoystick_Read` fails,
  and the interface at &33A0000 reads as an empty slot. Neither joystick
  control method works (`docs/port.md`).
- The keyboard buffer. OS_Byte &91 always finds it empty; only the
  unreferenced name entry reads it (`docs/port.md`).

## Documents

- Describe the data regions that are not yet described (`docs/tools.md`).
- Name the full game's workspace field at &65BE0, a step in the address
  sum for `debris_pool` (`docs/full-game.md`).
- Check the comments that `port_names.py` moved to the full game's
  listing where the code they describe changed (`docs/full-game.md`).
- Check on a real keyboard that INKEY -80 is the ' key (`docs/code.md`).
