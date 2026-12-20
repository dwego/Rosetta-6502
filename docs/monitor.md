# Memory monitor

A second window that shows what your program does with the machine's memory
while it runs: how full the ROM is, which RAM bytes are touched, how deep the
stack goes, which video registers are written, and how many CPU cycles each
scanline costs. It is for the Atari 2600, where 128 bytes of RAM and 76 cycles
per line leave no room for guessing.

```
 1 Overview  2 CPU  3 RAM  4 ROM  5 TIA  6 RIOT  7 Timing     <- pages
 ------------------------------------------------------------
 ROM   [#######-----------------]  278/4096  6.8%
 RAM symbols  ...    RAM touched  ...    Stack  ...
 ...
 RUNNING   P pause  B step  G line  F frame  R reload         <- state, keys
```

    ./main --machine 2600 --bin game.bin --listing game.lst --video --monitor

The monitor is off unless you ask for it, and the emulation is the same with it
on: a test runs the same program both ways and compares cycles, registers, RAM
and picture.

## Quick start

1. Assemble with DASM and ask for a **listing** (`-l`). Without it the monitor
   still works, but cannot say what is in the ROM or name your variables.

       dasm main.asm -f3 -ogame.bin -lgame.lst

2. Run the game with the monitor and keep it open while you work:

       ./main --machine 2600 --bin game.bin --listing game.lst \
              --video --monitor --watch

3. Edit, run the `dasm` command again. The game window reloads the new ROM,
   and the monitor reads the new listing and starts counting from zero. Both
   windows stay open.

A game window and a monitor window appear side by side. Click the monitor to
give it the keyboard: keys typed there never reach the game, and keys typed in
the game window never reach the monitor.

## Keys (monitor window focused)

| Key | Does |
|-----|------|
| `1`-`7`, click a tab, `Tab`, `Shift+Tab`, left/right | change page |
| up, down, page up, page down, mouse wheel | scroll lists (symbols, ROM ranges) |
| `P` or space | pause / resume the game |
| `B` | run one instruction (while paused) |
| `G` | run until the next scanline (while paused) |
| `F` | run until the next frame (while paused) |
| `T` | print the chip state in the terminal |
| `R` | reload the ROM |

Pause and stepping are the emulator's own debugger, the same one as the `P F G
B T R` keys of the game window, so the two never disagree. `--break ADDR`
works too. Closing the monitor window leaves the game running; closing the game
window ends the program.

## Static and runtime: two kinds of information

Every title is coloured by where its data comes from, because they answer
different questions.

* **Amber (static):** read from the ROM file and the listing before anything
  runs. It describes your source: how big, what is declared, what is
  referenced.
* **Green (runtime):** observed while the game runs. It describes what really
  happened, and only covers the code paths executed so far. A routine that
  never ran leaves no trace.

A static `refs` count of 3 next to a runtime `writes` of 0 means: the code
mentions that register, but it never executed.

## Pages

### 1 Overview

One line per question you ask most.

* **ROM** bar: bytes the listing emitted, out of the cartridge size, split into
  code, data, padding and free.
* **RAM symbols** (static) against **RAM touched** (runtime): if you declared
  40 bytes and only 12 are ever accessed, something is unused, or only runs in
  a mode you did not try yet.
* **Stack**: current depth and deepest depth seen.
* **Execution**: frame, scanlines per frame, beam position, total cycles, and
  the *busiest scanline*: cycles used out of 76.
* **Suspicious accesses**: the latest problems seen at run time, newest first:
  reading RAM that was never written, writing to ROM, `HMOVE` at a bad cycle,
  a frame with the wrong number of lines, and the stack writing over a
  variable. The same checks print as warnings in the terminal (and `--no-warnings`
  hides only that; the monitor still lists them).

### 2 CPU

Registers and flags (lit flag = 1), the next 16 instructions from `PC`
disassembled, the stack contents from the top, total cycles, and how many were
spent halted by `WSYNC`. Pause with `P`, then step with `B` and watch `PC`, the
flags and the registers change.

### 3 RAM

* A hex grid of the 128 bytes at `$80`-`$FF`. A **blue** cell was read in the
  last few frames, a **red** one was written. A line under a byte means a
  symbol covers it. Dim values were never accessed.
* The **heat map** on the right: one square per byte, brightness is the number
  of accesses on a logarithmic scale, from dark (never) to white (hottest). A
  byte that lights up when you did not expect it is the usual first clue to a
  stray write.
* The **symbols** list, from the listing: name, address, size, whether it came
  from `ds` or from an equate, the runtime reads and writes of its bytes, and
  the file that declared it. **Possible overlaps** come first, in red.

### 4 ROM

* Size, and the `NMI`, `RESET`, `IRQ` vectors from the end of the image.
* Occupancy totals with percentages.
* The **allocation map**: each pixel column is one byte for a 4 KiB cartridge
  (more for larger ones); blue is code, green data, brown padding, dark free.
  Data tables hiding inside code and the gap before the vectors show up at a
  glance.
* **Ranges**, scrollable: ROM offset, size, kind, the nearest global label and
  the source file. This is the "where did my bytes go" view: sort it by eye
  for the biggest items.

### 5 TIA

All 45 write registers in two columns: last value written, number of writes,
and `refs`, how many instructions in the listing address that register. Never
written registers are dimmed. The bottom line counts register reads
(collisions, inputs).

### 6 RIOT

The interval timer (`INTIM`, interval 1/8/64/1024 cycles, expired or still
counting), the joystick and switch ports with their direction registers, and
the number of timer and I/O accesses. Reading this page never touches the timer,
so it cannot change what the game sees.

### 7 Timing

A bar for every scanline of the last finished frame: how many of its 76 CPU
cycles your code was actually running. Green is comfortable, amber is above
half, red is within 4 cycles of the limit. The bars end where the game starts
waiting on `WSYNC`. A kernel that draws a picture line by line should be a flat
block; a spike over the limit is a line that will be drawn twice.

## Recipes

**"How much ROM do I have left?"** Page 4. Free bytes are the dark part of the
map and the `free` figure above it. If the numbers look wrong, read the notice
line at the top of the page (see "When the listing does not match").

**"My variable has a strange value."** Page 3. Find it in the symbols list and
look at its *writes*: if you expect two and it shows 6000, something writes it
every frame. Watch the grid while the game runs, or pause and use `B` to catch
the instruction (page 2). If the list shows *possible overlap*, two names
share a byte: fix the `org`/`ds` layout. Then page 1 tells you whether the
stack wrote over a variable.

**"The picture rolls or flickers."** Page 1 says how many lines a frame has
(262 for NTSC), page 7 shows which line goes over 76 cycles. Cut work from the
red lines, or move it to the vertical blank.

**"My sprite does not move."** Page 5: is the register (`RESP0`, `HMP0`,
`GRP0`) written at all? `refs` > 0 and `writes` = 0 means that code never
ran.

**"Will it fit on the cartridge?"** Page 1 or 4 after each build, using the
rebuild loop above to see the bar change.

## Reading the numbers correctly

* **Occupancy never assumes that zero means free.** Which bytes were emitted
  comes from the listing: instructions and data count, `ds` and `align`
  padding is shown separately (it takes space, but holds nothing), the rest is
  free. A `ds 20` that you use as a table of zeros is padding, not free.
* **Percentage** = (code + data + padding) / cartridge size.
* **RAM symbols**: `ds` reservations in a `seg.u` segment, plus equates such
  as `player_x = $83` **that an instruction uses as an address**. `color = $C8`
  used as `lda #color` is a constant, so it is not listed.
* **Overlaps** are *possible*: DASM programs overlay variables on purpose
  (two game modes sharing the same bytes). The monitor points them out; you
  decide.
* **Stack depth** only counts after the program sets the stack pointer with
  `TXS`, and only while the stack lives in RAM. Games that point the stack at
  the TIA to write a register with `PHP` are not counted as 200 bytes deep.
* **Cycles per scanline** count an instruction on the line where it started;
  one that crosses a line boundary is not split.
* Bank-switched ROM: ranges and the map use the offset inside the image, not
  `bank:address`. `rorg` is understood.

## When the listing does not match

The monitor compares every byte shown in the listing with the ROM. The top of
page 4 (and page 1) turns red when they differ: `Listing does not match ROM:
N bytes differ`. That is a stale listing: you rebuilt the ROM but not the
listing, or passed the listing of another build.

Another notice, `N lines of unknown length`, means the listing truncated a long
line (DASM prints 4 bytes per line, then `*`) and the length could not be worked
out, for example `ds SOME_EXPRESSION` before an `org`. The occupancy is then a
lower bound.

## Limitations

* Atari 2600 only. Other machines need a small adapter (see below).
* Static analysis reads **DASM** listings (`dasm -l`). A `ca65` listing has a
  different format and is not supported; with ca65 you still get every runtime
  page.
* Needs `--video`; the monitor is a window.
* The monitor window redraws every third frame to stay cheap; with it open the
  emulator does a little more work on each memory access.
* Only reads and writes the CPU performs are counted: `WSYNC` waits, TIA
  drawing and DMA-like effects are not memory accesses.
* Runtime pages describe the current ROM from power-on: they reset when the ROM
  is reloaded.

## For developers

The monitor is split so that nothing in it depends on the 2600 except one file.

| File | Role |
|------|------|
| `include/observer.h` | hooks a machine calls: access, instruction, frame, reset, warning |
| `src/monitor/listing.c` | DASM listing parser |
| `src/monitor/analysis.c` | static analysis: ROM map, RAM symbols, overlaps, register references |
| `src/monitor/monitor.c` | runtime statistics, stack tracking, rebuild detection |
| `src/monitor/ui.c` | draws the pages into a pixel buffer (no SDL) |
| `src/monitor/window.c` | the SDL window |
| `src/monitor/target_atari2600.c` | the `MonitorTarget` of the 2600: memory map, register names |
| `tests/instructions/monitor/` | tests |

The machine calls the observer **after** it has done the work, so an observer
cannot change emulation; without one each hook is a single pointer test. To
monitor another machine, fill in a `MonitorTarget` (RAM range, register names,
address decoding, access to ROM and CPU) and call the observer hooks from its
bus.
