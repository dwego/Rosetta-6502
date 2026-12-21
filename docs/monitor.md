# Memory monitor

A second window that shows what your Atari 2600 program does with the
machine's memory while it runs. It answers questions like:

* How full is my ROM? Where did the bytes go?
* Which variables do I have, which ones does the game really touch, and does
  something write over them?
* How deep does the stack get?
* Which video registers does my code write, and how often?
* Does every scanline fit in the 76 CPU cycles the TV gives me?

```
./main --machine 2600 --bin game.bin --listing game.lst --video --monitor
```

The monitor is optional. Without `--monitor` nothing changes, and with it the
emulation is the same: a test runs one program both ways and compares cycles,
registers, RAM and picture.

Contents: [Try it in two minutes](#try-it-in-two-minutes) ·
[Use it on your game](#use-it-on-your-game) · [The window](#the-window) ·
[Static and runtime](#static-and-runtime) · [The seven pages](#the-seven-pages) ·
[Finding problems](#finding-problems) · [How the numbers are made](#how-the-numbers-are-made) ·
[Troubleshooting](#troubleshooting) · [Limitations](#limitations) ·
[For developers](#for-developers)

---

## Try it in two minutes

The repository has a small game made to be inspected:
[examples/2600/monitor-demo/game.asm](../examples/2600/monitor-demo/game.asm).
It draws a scrolling rainbow and a white bar that you move up and down with the
joystick (arrow keys or W/S). You need [DASM](https://dasm-assembler.github.io/)
(`brew install dasm`, or `apt install dasm`).

```bash
make                                    # build the emulator
cd examples/2600/monitor-demo
dasm game.asm -f3 -ogame.bin -lgame.lst # -l asks for the listing
cd ../../..
./main --machine 2600 \
       --bin examples/2600/monitor-demo/game.bin \
       --listing examples/2600/monitor-demo/game.lst \
       --video --monitor
```

Two windows open: the game, and the monitor. Click the monitor, press `3`, and
watch the RAM page while you move the bar in the game window.

The demo has three builds with a deliberate mistake each, to see how the
monitor shows problems (see [Finding problems](#finding-problems)):

```bash
dasm game.asm -f3 -ogame-overlap.bin  -lgame-overlap.lst  -DOVERLAP=1
dasm game.asm -f3 -ogame-overscan.bin -lgame-overscan.lst -DOVERSCAN=33
dasm game.asm -f3 -ogame-slowline.bin -lgame-slowline.lst -DSLOWLINE=1
```

---

## Use it on your game

1. **Assemble with a listing.** The `-l` option makes DASM write a text file
   that says, line by line, which bytes your source produced. It is what lets
   the monitor name your variables and tell used ROM from free ROM.

   ```bash
   dasm main.asm -f3 -ogame.bin -lgame.lst
   ```

   `-f3` is the raw format the emulator loads. The listing must be written by
   the same run as the `.bin`.

2. **Run with the monitor, and keep it open while you work:**

   ```bash
   ./main --machine 2600 --bin game.bin --listing game.lst \
          --video --monitor --watch
   ```

3. **Edit, then run the `dasm` command again.** The game window reloads the
   new ROM. The monitor reads the new listing, redoes the static analysis and
   starts the runtime counters from zero. Neither window closes. Changes are
   noticed within about half a second.

If your project has a build script, point the run command at its outputs. For
example, a `build.sh` that runs `dasm main.asm -f3 -ogame.bin -lgame.lst`
works with the command above unchanged.

### Options

| Option | Meaning |
|--------|---------|
| `--monitor` | open the monitor window. Needs `--video` and the 2600 machine |
| `--listing FILE` | DASM listing, for the static analysis. Optional, but only with it will you see symbols and ROM occupancy |
| `--mapper NAME` | only if the cartridge type is not the usual one for its size (`f4sc`, `e0`...) |
| `--watch` | reload the ROM, and with it the monitor, when the file changes |
| `--clean-ram`, `--seed N` | same as without the monitor: zeroed RAM, or the same garbage again |
| `--no-warnings` | stop printing warnings in the terminal. The monitor still lists them |
| `--break ADDR` | pause when the program counter reaches an address |

Without `--listing` the runtime pages work in full. The static parts say what
is missing instead of guessing.

---

## The window

The top row has the seven pages. The bottom row shows the state of the game
(`RUNNING`, `PAUSED` or `HALTED` after a CPU jam) and the keys.

**Keys** (click the monitor window first, so it has the keyboard; keys typed
there never reach the game, and the game's keys never reach the monitor):

| Key | Does |
|-----|------|
| `1` to `7`, or click a tab | go to a page |
| `Tab`, `Shift+Tab`, left, right | next, previous page |
| up, down, page up, page down, mouse wheel | scroll a long list |
| `P` or space | pause or resume the game |
| `B` | run one instruction (when paused) |
| `G` | run to the next scanline (when paused) |
| `F` | run to the next frame (when paused) |
| `T` | print the chip state in the terminal |
| `R` | reload the ROM |

Pause and stepping are the emulator's own debugger, the same as the `P F G B T
R` keys in the game window, so both always agree. Closing the monitor leaves
the game running. Closing the game window ends the program.

**Colours.**

| Colour | Means |
|--------|-------|
| amber title | *static*: read from the ROM and the listing |
| green title | *runtime*: observed while the game runs |
| blue cell in the RAM grid | read in the last few frames |
| red cell in the RAM grid | written in the last few frames |
| red text | a problem |

The picture refreshes about 20 times a second. It is a window onto the game, so
a counter that changes 60 times a second will look like a blur of changing
numbers.

---

## Static and runtime

The monitor shows two different kinds of knowledge, and never mixes them
without saying so.

| | **Static** (amber) | **Runtime** (green) |
|---|---|---|
| Comes from | the `.bin` and the `.lst`, before anything runs | what the emulator sees the CPU do |
| Describes | your source: what you wrote and declared | the execution: what actually happened |
| Complete? | whole program | only the code that has run so far |
| Examples | ROM occupancy, variables and addresses, possible overlaps, how many instructions mention each video register, the vectors | RAM contents and accesses, stack depth, register values, writes per register, cycles per scanline, warnings |
| Needs | `--listing` (vectors work without it) | nothing |

Read them together. A line like this on the TIA page is typical:

    GRP1    00    writes 2    refs 0

`refs 0` (static): no instruction in your source writes GRP1. `writes 2`
(runtime): it was written twice anyway. By whom? By the start-up routine that
clears every register, which does not name each one. Now compare:

    GRP0    00    writes 45890    refs 1

One instruction in your source, executed 45,890 times (the picture loop, once
per line, for 240 frames).

If `refs` is above zero and `writes` is zero, the code is there but has never
run. That is the quickest way to find a branch you never tested.

---

## The seven pages

The pictures are the monitor running the demo game after four seconds.

### 1 Overview

![Overview page](images/monitor-overview.png)

The answers you want at a glance.

* **ROM** *(static).* How much of the cartridge the program really occupies:
  code and data. Here 160 of 4096 bytes, 3.9%. Below the bar: the mapper, the
  size, the number of banks, then the bytes of each kind: used, reserved (the
  vectors), free, padding and unknown. See
  [How the numbers are made](#how-the-numbers-are-made).
* **RAM symbols** *(static)* against **RAM touched** *(runtime).* The first is
  how many of the 128 bytes you declared a name for; the second is how many have
  been read or written. In the picture, 3 against 128: the start-up code
  clears all RAM, which touches every byte once, so "touched" is always full
  on a game that does that. The heat map on the RAM page is more useful.
* **Stack** *(runtime).* Current depth and the deepest seen: 2 now, 5 max.
  Counting starts at the first `JSR` after the program sets the stack pointer
  (see [How the numbers are made](#how-the-numbers-are-made)).
* **Execution** *(runtime).* The frame number, lines in the last frame (262 is
  right for NTSC), the beam position, total cycles and instructions, and the
  busiest scanline: 78 cycles out of 76 on line 3. (It can exceed 76 slightly,
  see the Timing page.)
* **Suspicious accesses** *(runtime).* The most recent problems, newest first,
  with the address of the instruction and the scanline. It lists reading RAM
  that was never written, writing to ROM, `HMOVE` at the wrong moment, a frame
  with the wrong number of lines and the stack writing over a variable. The
  terminal prints the same things unless you use `--no-warnings`.

### 2 CPU

![CPU page](images/monitor-cpu.png)

* **Registers.** `PC`, `A`, `X`, `Y`, `SP`, and the flags `N V - B D I Z C`.
  A lit flag is 1; `P` is the whole status byte.
* **Next instructions.** The 16 instructions from `PC`, disassembled. The
  first one, in lilac, is the next to run.
* **Stack.** The bytes on the stack, top first, with their addresses. Here
  `$FE: 10` and `$FF: F0` is the return address `$F010` of the `JSR` in the
  main loop (this snapshot was taken inside `vertical_sync`).
* **Cycles.** Total cycles, and how many the CPU spent held by `WSYNC` (the
  program waiting for the end of the scanline).

Pause the game (`P`) and press `B` to step one instruction at a time. This page
and the RAM page change as you step, so you can watch a single instruction do
its work.

### 3 RAM

![RAM page](images/monitor-ram.png)

* **Contents.** The 128 bytes at `$80`-`$FF` in hexadecimal, 16 per row. A
  **blue** cell was read recently, a **red** cell was written recently. A thin
  line under a byte means one of your symbols covers it. In the picture,
  `$80`-`$82` are your three variables. The red cells at the bottom, `$FB` to
  `$FF`, are the stack: return addresses and a saved byte.
* **Heat map.** One square per byte, coloured by how many times it has been
  accessed, on a logarithmic scale: dark for almost never, white for the most
  accessed. A byte that lights up where you did not expect it is the first clue
  to a stray write.
* **Symbols** *(static names, runtime counts).* Name, address, size, `ds` (a
  reservation) or `equ` (an equate used as an address), then how many times its
  bytes were read and written, and the file that declares it.

  | Symbol | Reads | Writes | What it tells you |
  |--------|-------|--------|-------------------|
  | `frame` | 46,366 | 240 | incremented once per frame, read by the picture loop |
  | `bar_y` | 45,888 | 2 | compared on every one of the 192 lines, written only at start-up |
  | `color` | 0 | 240 | written every frame and never read: a variable you can delete |

  `color` is a real finding in the demo: it is set every frame but nothing uses
  it.
* **Possible overlaps** appear first, in red. See
  [Finding problems](#finding-problems).

### 4 ROM

![ROM page](images/monitor-rom.png)

* **Header.** Mapper, size and number of banks.
* **Legend.** The six kinds of byte: free, code, data, padding, reserved,
  unknown.
* **Banks.** One row each: its number, the offsets in the file, the addresses
  the CPU sees it at, a bar of what is in it and the percentage used. The green
  mark and `active` show the bank the CPU is reading now. `>` marks the bank
  you are looking at.
* **The selected bank.** Its totals, its own `NMI`, `RESET` and `IRQ` vectors
  and its allocation map: each pixel column is 8 bytes of a 4 KiB bank.
* **Ranges.** Every stretch of bytes of that bank: offset, CPU address, size,
  kind, nearest preceding global label and file. `V` switches to **Source**,
  which lists the lines of that bank with their labels, instructions and data.

| Key | On the ROM page |
|-----|-----------------|
| `[` `]` (or `,` `.`) | previous / next bank |
| `A` | follow the active bank again |
| `V` | ranges or source |
| click on a bank row | select it |
| up / down, page keys, wheel | scroll the list |

Looking at a bank only reads the ROM image. It never touches a hotspot, so it
cannot switch banks or disturb the game.

Offsets are positions inside the image (`00000` is the first byte of the file),
not CPU addresses: the cartridge at `$F000` shows as `00000`.

#### Banked cartridges

![ROM page with eight banks](images/monitor-rom-banks.png)

This is [examples/2600/banks-demo](../examples/2600/banks-demo/game.asm), a
32 KiB F4 cartridge. DASM fills all of it, but the program occupies under 2%.
Build it with `dasm game.asm -f3 -ogame.bin -lgame.lst`.

Lay a banked program out so that the listing says where everything is:

```asm
    seg bank1
    org  $1000      ; place in the file
    rorg $f000      ; address the CPU sees
```

`org` gives the offset and `rorg` the address, so two banks that both use
`$F000` stay separate: their labels and instructions are never mixed.

To set space aside on purpose, start its label or segment name with
`reserved`:

```asm
ReservedSaveArea
    ds 2048, $00
```

### 5 TIA

![TIA page](images/monitor-tia.png)

The 45 video and sound registers the CPU can write, in two columns.

| Column | Kind | Meaning |
|--------|------|---------|
| `val` | runtime | the last value written. `--` if it never was |
| `writes` | runtime | how many times it was written |
| `refs` | static | how many instructions in your listing address that register |

Registers that were never written are dimmed. Registers written only by the
start-up clear (`writes 2`, `refs 0`) look touched but are not yours. The
registers the game really drive stand out: `WSYNC` 54,016 writes, `COLUBK` and
`GRP0` 45,890 each. Below the table, the number of times the CPU *read* a
register (collision flags and inputs).

### 6 RIOT

![RIOT page](images/monitor-riot.png)

The chip with the timer and the I/O ports.

* **Timer.** The value `INTIM` would return now, the interval selected
  (1, 8, 64 or 1024 cycles per tick) and whether it is *counting* or
  *EXPIRED*. When it reaches zero it keeps counting down once per cycle
  (`$FF`, `$FE`...), so the number you see after `EXPIRED` is meaningless by
  itself. The demo starts it with `TIM64T` for the vertical blank, so it has run out
  long before the frame ends and you will usually see `EXPIRED`.
* **Ports.** `SWCHA` (joysticks, a pressed direction reads as 0) and `SWCHB`
  (console switches) with their direction registers.
* **Accesses.** How many times the CPU read and wrote timer, port and RAM
  addresses, and how many ROM bytes it read.

This page only looks: reading the timer here does not clear its flag, so it
cannot change what your game sees.

### 7 Timing

![Timing page](images/monitor-timing.png)

One vertical bar per scanline of the last finished frame, as tall as the number
of CPU cycles your code ran on that line. A scanline lasts 76 cycles, so the
top of the chart is the limit. **Green** is under half a line, **amber** over
half, **red** within four cycles of the limit.

How to read the demo:

* The tall red block at the left is the vertical blank. It is red because the
  game waits there by repeating `lda INTIM / bne`, and a loop that is
  *running* counts as busy. That is expected: the question is not whether that
  loop is busy but whether the code in it finished before the timer ran out.
* The flat green block is the picture: 192 lines, each doing about 30 cycles of
  work and then waiting on `WSYNC`. Everything above the green is free time.
* The little block at the right is the overscan, mostly waiting.

A kernel that draws line by line should look like that flat block. A bar that
touches the top *inside the picture* is a line that costs more than 76 cycles:
see [Finding problems](#finding-problems).

An instruction is counted on the scanline where it **started**. One that
begins at cycle 75 and ends on the next line counts completely on the first,
which is why the busiest line can read 78 of 76.

---

## Finding problems

### "Two of my variables share a byte"

Build the overlap variant of the demo. It declares `blink` at `$81`, which is
where `bar_y` already lives.

![RAM page with an overlap](images/monitor-ram-overlap.png)

The first line of the symbols list is red: *possible overlap at $81: bar_y and
blink*. Both symbols show identical access counts, because they are the same
byte. The Overview page counts it too: `1 overlaps`.

It says *possible* because programs sometimes overlay variables on purpose, for
example two game modes sharing the same bytes. The monitor shows it; you
decide. The fix, when it is a mistake, is in your `org` and `ds` lines.

### "The frame has the wrong number of lines"

Build the variant with `-DOVERSCAN=33`: three extra overscan lines.

![Overview page with a warning](images/monitor-overview-warning.png)

The Overview page now says *265 lines* and lists *frame has 265 scanlines, NTSC
expects 262* in red, with the address of the instruction. On a TV this makes
the picture roll. A frame of the wrong length is the first thing to check when
the image jumps.

### "One scanline does too much"

Build with `-DSLOWLINE=1`: one picture line runs a long delay loop.

![Timing page with a slow line](images/monitor-timing-slowline.png)

A single red bar stands in the middle of the flat green block, and the frame has
263 lines because that line ran past the start of the next one. Find the line
number on the bottom axis, and look for the code that is different on that
line. On a real console this is the glitch where one row of the picture is
drawn twice.

### "A variable has a strange value"

1. Page 3. Find it in the symbols list and read its *writes*. If you expect
   two writes and it shows 6,000, something writes it every frame.
2. Watch the grid while the game runs: a red cell is a write in the last few
   frames. Pause with `P`, then use `B` to step until it turns red, and look at
   `PC` on page 2 to see which instruction did it.
3. Look at page 1. *stack wrote over variable NAME* means a `JSR` or `PHA` put
   a byte on top of your variable: the stack grew too deep. The stack depth is
   on the same page.

### "My sprite does not move"

Page 5. Is the register (`GRP0`, `RESP0`, `HMP0`...) written at all? If `refs`
is above zero and `writes` is zero, that code has never run: some condition
before it is never true.

### "Will it still fit?"

Page 4 after each rebuild, with `--watch` on. The `free` figure and the map
change as you add code.

---

## How the numbers are made

**ROM bytes are classified from the listing, never from their value.**

| Kind | What it is |
|------|------------|
| code | bytes of instructions |
| data | `.byte`, `.word`, `dc`, `dv`, `hex`, `incbin`; also a `ds` with its own label that an instruction of the same bank reads |
| padding | other `ds`, and `align` |
| reserved | mapper hotspots, the vectors, Superchip or FA cartridge RAM, and anything under a `reserved` label or segment |
| free | no source line put a byte there, and the assembler filled the gap with one value |
| unknown | the listing cannot say |

Hotspots are `$FF8-$FF9` (F8), `$FF6-$FF9` (F6) and `$FF4-$FFB` (F4) of every
bank. Vectors are the last six bytes of every 4 KiB bank.

A gap is **unknown** instead of free when there is no listing, when the listing
does not match the ROM, when it has `list off`, when the gap follows a line of
unknown length, or when its bytes differ from each other.

**Percentage used** is (code + data) / capacity. Padding, reserved and unknown
bytes are shown apart and are not counted.

**Long lines of data.** DASM shows only the first four bytes of a line and puts
a `*` after them. The monitor works out the real length from the address of
the next line, or from your source (`ds 20`, `.byte` with six values), or from
the size of the file for `incbin`. If it cannot, it counts the four bytes and
says so (see Troubleshooting).

**RAM symbols** are the `ds` reservations in `seg.u` segments, plus equates
like `player_x = $83` **when an instruction uses them as an address**. A
constant such as `color = $C8` used as `lda #color` is not a variable, and is
not listed.

**Overlaps** compare the byte ranges of those symbols.

**Register references (`refs`)** count the instructions in the listing whose
operand is a TIA register. Indexed forms (`sta WSYNC,x`) are counted on their
base. `JSR` and `JMP` are not accesses.

**Stack depth** is `$FF` minus `SP`. It starts counting at the first `JSR` after
a `TXS`. Before that, start-up code often clears RAM by pointing the stack at
each byte and pushing (`txs` / `pha`), which would otherwise look like a
127-byte stack writing over every variable. It also counts only while the stack
is inside RAM: games that aim `SP` at the TIA to write a register with `PHP`
are not "200 bytes deep".

**RAM, register and timer accesses** are the reads and writes the CPU makes
through the bus, as they happen, including the reads of the opcode and
operands. The timer, `WSYNC` waits and what the TIA draws are not accesses.

**Cycles per scanline** add up the cycles of each instruction on the scanline
it started on. Time the CPU spends held by `WSYNC` is not counted as busy.

---

## Troubleshooting

| You see | Because | Do |
|---------|---------|----|
| `--monitor needs --video and the 2600 machine` | the monitor is a window and only exists for the 2600 | add `--video`, and `--machine 2600` or an `.a26` file |
| `--listing is only used by --monitor` | `--listing` alone does nothing | add `--monitor` |
| `No listing: run dasm -l and pass --listing FILE.` | no listing given | assemble with `-l` and pass it |
| `Cannot read the listing file.` | wrong path, or an unreadable file | check the path. It is read again when the file changes |
| red `Listing does not match ROM: N bytes differ` | the `.lst` belongs to another build than the `.bin` | rebuild both with one `dasm` command |
| `N lines of unknown length: occupancy is a lower bound` | a long line whose size could not be worked out, for example `ds SOME_EXPRESSION` followed by an `org` | use a number; the bytes after it show as unknown |
| fewer symbols than you expect | an equate such as `speed = $90` only counts when an instruction uses it as an address (`lda speed`), not when it is only used as `#speed`. Variables outside `$80`-`$FF` are not RAM | check how the variable is used |
| `RAM touched 128/128` and every TIA register shows `writes 2` | the start-up routine clears all RAM and registers | normal. Read the heat map, `refs`, and the symbol counts instead |
| `Stack: waiting for the first JSR` | no `JSR` has run since the stack pointer was set | normal in the first frame, and in programs that never call subroutines |
| red block over the whole vertical blank | the game waits there by polling the timer, which keeps the CPU running | normal. Look at the picture lines |
| `HALTED` | the CPU met a `JAM` opcode: the game crashed | the CPU page shows the `PC`. The terminal has more |
| keys do nothing | the window you are typing in is not the monitor | click it first |

---

## Limitations

* The Atari 2600 only. Other machines need an adapter (see below).
* Static analysis reads **DASM** listings. The listing of `ca65` has a
  different format and is not supported. With `ca65` you still get every
  runtime page.
* The monitor is a window, so it needs `--video`.
* Banks: F8, F6, F4 (with or without Superchip) are covered by tests. FA, E0
  and 3F use the same pages, but were not tried with a real program.
* A `rorg` whose value is a symbol or an expression is not followed: write a
  number.
* A table written as two `ds` lines is data only up to the second one, unless
  that one has its own label.
* The CPU and Timing pages do not say which bank an address belongs to.
* The runtime pages cover what has run since power-on, and start again when the
  ROM is reloaded.
* The keyboard separation between the monitor and the game depends on which
  window has focus, and was checked only with a stand-in display. Linux was not
  tested.

---

## For developers

The monitor is built so that only one file knows about the Atari 2600.

| File | Role |
|------|------|
| `include/observer.h` | the hooks a machine calls: access, instruction, frame, reset, warning |
| `src/monitor/listing.c` | DASM listing parser |
| `src/monitor/analysis.c` | static analysis: ROM map, RAM symbols, overlaps, register references |
| `src/monitor/monitor.c` | runtime statistics, stack tracking, detection of a rebuilt listing |
| `src/monitor/ui.c` | draws the pages into a pixel buffer, with no SDL |
| `src/monitor/window.c` | the SDL window and its events |
| `src/monitor/target_atari2600.c` | the `MonitorTarget` of the 2600: memory map, register names |
| `tests/instructions/monitor/` | tests |

The machine calls the observer **after** it did the work, so an observer cannot
change the emulation. With none installed, each hook is one pointer test. The
video window hands the monitor window's events to it through
`video_set_companion`.

To monitor another machine, fill in a `MonitorTarget` (RAM range, register
names, address decoding, access to the ROM image and the CPU) and call the
observer hooks from that machine's bus.

Run the tests with `make test`. They cover the listing parser (including
truncated byte sequences), ROM classification, bank-switched cartridges, RAM overlaps, stack tracking, access
counters, start and stop of the monitor, and identical execution with and
without it.
