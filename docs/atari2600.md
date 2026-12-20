# Atari 2600

    make atari                          # build and run the template
    make atari GAME=games/mine.asm      # your game
    ./main --bin game.a26 --video       # .a26 selects the machine
    ./main --machine 2600 --bin game.bin --video

Start from [examples/2600/template.asm](../examples/2600/template.asm), which
includes [vcs.inc](../examples/2600/vcs.inc). `make atari` needs `cc65` and
watches the built file: run it again in another terminal, or rebuild the
binary, and the window reloads.

## Controls

| Keys | Function |
|------|----------|
| arrows or WASD, Z or space | player 0 joystick and fire |
| I J K L, U | player 1 joystick and fire |
| Enter, right Shift | game reset, game select |
| 1, 2 | difficulty switch of player 0, player 1 |
| 3 | colour / black-and-white switch |
| mouse (with `--paddle`) | paddle 0 |
| Esc | quit |

## Options

| Option | Effect |
|--------|--------|
| `--pal` | 312 lines, 50 Hz, PAL colours |
| `--no-phosphor` | show each frame alone; default fills in pixels that flicker against black |
| `--full-frame` | show every scanline, including the blank ones |
| `--mapper NAME` | `2k 4k f8 f6 f4 f8sc f6sc f4sc fa e0 3f`; default: by size |
| `--clean-ram` | zeroed RAM; default is garbage, as on the console |
| `--seed N` | repeat the garbage of a previous run (printed at start) |
| `--no-warnings` | silence the checks below |
| `--watch` | reload when the file changes |
| `--trace N` | print the first N instructions |
| `--break ADDR` | pause when the program counter gets there (hex) |
| `--frames N --shot FILE` | run without a window and save the picture |
| `--monitor` | memory analysis window, needs `--video` ([monitor.md](monitor.md)) |
| `--listing FILE` | DASM listing (`dasm -l`) for the monitor's static analysis |

## Debugging

In the window: **P** pause, **F** one frame, **G** one scanline, **B** one
instruction, **T** print chip state and RAM, **R** reload. While paused the
frame being drawn is shown over a dimmed previous one, with the beam in white.
Text goes to the terminal.

## Memory monitor

`--monitor` opens a second window with seven pages: overview, CPU, RAM, ROM,
TIA, RIOT and timing. It shows how full the ROM is, which RAM bytes are
touched, the stack depth, the video register writes and the CPU cycles spent
on each scanline. Add `--listing game.lst` (from `dasm -l`) to name your
variables and map the ROM. See [monitor.md](monitor.md).

    dasm main.asm -f3 -ogame.bin -lgame.lst
    ./main --machine 2600 --bin game.bin --listing game.lst --video --monitor --watch

## Warnings

Things that look fine in an emulator and fail on a console:

- a frame that is not 262 lines (312 in PAL)
- reading RAM that was never written
- `HMOVE` away from the start of a line
- changing `HMxx` less than 24 cycles after `HMOVE`
- writing to ROM

## Accuracy and limits

- All NMOS opcodes run, documented or not; the `JAM` ones stop the CPU as on
  the real chip. `scripts/opcode-test.sh` checks registers, memory and cycle
  counts against cases recorded from a 6502.
- The TIA is modelled per colour clock, but not at transistor level. Very
  unusual tricks (mid-line `NUSIZ` or `RESPx` abuse, late `HMOVE` variants)
  may differ. Colours and sound are approximations.
- Indexed reads that do not cross a page, dummy bus accesses and open-bus
  values are simplified.
- Not supported: SECAM, keypads and other controllers, DPC and ARM cartridges,
  and bank switching schemes not listed above.

Check a finished game on [Stella](https://stella-emu.github.io/) or real
hardware too.
