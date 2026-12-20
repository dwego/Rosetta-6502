
# Rosetta-6502

[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

**Rosetta-6502** is a cycle-accurate, from-scratch implementation of the MOS 6502 CPU —  
the legendary 8-bit processor found in the Apple II, Commodore 64, NES, Atari 2600,  
and countless embedded systems.

This project aims to be both a **faithful emulator** and a **learning tool**, offering:

- A clean, modern C11 codebase
- A modular bus and memory system
- Extensible MMIO interfaces (software-defined hardware) - **COMING SOON**
- A complete opcode table with per-instruction folders
- Cycle-accurate execution and timing helpers
- A RAM visualizer (ncurses), execution traces and, for the Atari 2600, a live [memory monitor](docs/monitor.md)
- Support for assembling and running real 6502 firmware via `ca65`/`ld65`

Rosetta-6502 is designed to act as a *bridge* (“Rosetta”) between:

### **Classic 8-bit CPUs**
Deeply accurate replication of 6502 hardware behavior.

### **Modern development workflows**
Clean architecture, test suites, modular components, and readable code.

Whether you are building a retro-inspired computer, writing 6502 assembly,  
creating BIOS routines, or studying how classic machines worked internally

---

## Platform Compatibility

Rosetta-6502 currently supports:

- **macOS**
- **Linux**

Other platforms are not officially supported.

---

# Quick start

```bash
brew install sdl2 cc65            # macOS;  Linux: apt install libsdl2-dev libncurses-dev cc65
make                              # builds ./main
make game                         # a small game on the Rosetta console
make atari                        # the Atari 2600 template, reloads when rebuilt
make test                         # unit tests
```

Arrows or WASD move, Z or space is the button, Esc quits.

# Machines

| Machine | Run | Reference |
|---------|-----|-----------|
| Rosetta console (default) | `./main --bin game.bin --video` | [docs/hardware.md](docs/hardware.md) |
| Atari 2600 (NTSC and PAL) | `./main --bin game.a26 --video` | [docs/atari2600.md](docs/atari2600.md) |

The Atari 2600 emulation covers all NMOS opcodes (documented
or not), the TIA drawn per colour clock, the RIOT timer and RAM, and the common
bank-switching schemes (`2k 4k f8 f6 f4 f8sc f6sc f4sc fa e0 3f`).

# Tools for game developers

| I want to... | Use | Read |
|--------------|-----|------|
| write and run my first game | `make game`, `make atari` | [docs/making-games.md](docs/making-games.md) |
| rebuild and see the result at once | `--watch` | [docs/atari2600.md](docs/atari2600.md) |
| see how full the ROM and RAM are, find stray writes, count cycles per line | `--monitor --listing game.lst` | [docs/monitor.md](docs/monitor.md) |
| pause, step by instruction, line or frame; trace; breakpoints | `P F G B T R`, `--trace`, `--break` | [docs/atari2600.md](docs/atari2600.md) |
| be warned about things that break on a real console | on by default | [docs/atari2600.md](docs/atari2600.md) |
| run without a window and save a picture | `--frames N --shot out.ppm` | [docs/making-games.md](docs/making-games.md) |

The monitor in one line, for a DASM project:

```bash
dasm main.asm -f3 -ogame.bin -lgame.lst
./main --machine 2600 --bin game.bin --listing game.lst --video --monitor --watch
```

`scripts/functional-test.sh` validates the CPU with Klaus Dormann's 6502
functional test.

---

# Building Rosetta-6502

### Prerequisites

- `clang` or any C11-compatible compiler  
- `make`  
- `ncurses` development headers  
- `SDL2` (`brew install sdl2` or `apt install libsdl2-dev`)  
- optional: `cc65` (to build custom 6502 firmware)

### Build

```bash
make
```

Artifacts:

* Executable: `./main`
* Object files: `./build/**`

---

# Running Custom 6502 Firmware

Rosetta-6502 can load and execute **raw 6502 binaries** (produced by `ca65` + `ld65`) using:

```bash
./main --bin firmware.bin
```

Firmware is placed at ROM address `$E000`, then executed from the 6502 reset vector at `$FFFC`.

# Documentation

* [docs/firmware.md](./docs/firmware.md) — building firmware, addressing modes, linker config
* [docs/instructions.md](./docs/instructions.md) — detailed notes on all opcodes 
* [docs/debug.md](./docs/debug.md) — detailed to how debug your firmware
* [docs/examples.md](./docs/examples.md) - detailed to how execute any example
* [docs/making-games.md](./docs/making-games.md) — writing, building and running a game
* [docs/atari2600.md](./docs/atari2600.md) — the Atari 2600: options, controls, debugging, accuracy
* [docs/monitor.md](./docs/monitor.md) — memory analysis monitor: ROM and RAM use, stack, video registers, cycles per line
* [docs/hardware.md](./docs/hardware.md) — the Rosetta console: memory map, registers, sound
* [PROJECT_STYLE.md](./PROJECT_STYLE.md) and [CONTRIBUTING.md](./CONTRIBUTING.md) — how to contribute

---

# External Resources

* 6502 Tutorials: [http://6502.org/tutorials/](http://6502.org/tutorials/)
* cc65 Documentation: [https://cc65.github.io/doc/](https://cc65.github.io/doc/)
* Unity Test Framework: [https://github.com/ThrowTheSwitch/Unity](https://github.com/ThrowTheSwitch/Unity)

---
