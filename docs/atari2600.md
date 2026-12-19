# Atari 2600

    ./main --bin game.a26 --video            # .a26 selects the machine
    ./main --machine 2600 --bin game.bin --video
    make demo2600                            # examples/2600/demo.asm

Controls: arrows or WASD (player 0 joystick), Z or space (fire), Enter (game
reset), right Shift (game select), Esc (quit).

## Supported

- 6507 with the 13-bit address bus and its mirrors
- TIA: playfield, two players, two missiles, ball, NUSIZ copies and sizes,
  reflection, priority and score modes, vertical delay, HMOVE, collisions,
  WSYNC, two audio channels
- RIOT: RAM, joystick and switch ports, interval timer
- Cartridges: 2K, 4K, 8K (F8), 16K (F6), 32K (F4)

## Not supported yet

- Undocumented opcodes: a game that uses one stops with "CPU halted"
- PAL and SECAM timing and colours
- Paddles, second joystick, difficulty and colour switches
- Other bank switching schemes (E0, 3F, Superchip and so on)

## Accuracy

Writes reach the TIA on the last cycle of the instruction. Fine details of the
real chip (delayed playfield and HMOVE quirks, exact audio polynomials, the
palette) are approximated, so some games will show glitches.
