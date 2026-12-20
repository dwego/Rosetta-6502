# Writing a game for Rosetta-6502

You write 6502 assembly, turn it into a binary with `ca65` and `ld65`, and run
that binary on the emulator. There are two targets:

| | Rosetta console | Atari 2600 |
|---|---|---|
| What it is | made up for this project | the real 1977 machine |
| Screen | 256x240, tiles and 64 sprites | 160 wide, drawn line by line by your code |
| RAM | about 52 KiB | 128 bytes |
| Difficulty | start here | hard: your code must keep up with the TV beam |
| Reference | [hardware.md](hardware.md) | [atari2600.md](atari2600.md) |

## 1. Install and build

    brew install cc65 sdl2                      # macOS
    sudo apt install cc65 libsdl2-dev libncurses-dev   # Debian, Ubuntu
    make

## 2. Run the examples

    make game      # Rosetta console: catch the coins
    make atari     # Atari 2600 template

Arrows or WASD move, Z or space is the button, Esc quits.

## 3. A first program (Rosetta console)

Create `mygame/main.asm`. It writes HI and lets you change the tone with the
button:

```asm
        .setcpu "6502"

PAD        = $D002
CTRL       = $D005
SOUND_LO   = $D006
SOUND_HI   = $D007
SOUND_CTRL = $D008
SCREEN     = $D100              ; text mode, 16 x 16 characters

        .segment "ZEROPAGE"
frame:  .res 1

        .segment "CODE"
reset:  sei
        cld
        ldx #$FF
        txs
        lda #'H'
        sta SCREEN
        lda #'I'
        sta SCREEN + 1
        lda #<440
        sta SOUND_LO
        lda #>440
        sta SOUND_HI
        lda #1                  ; NMI once per frame
        sta CTRL

main:   lda frame               ; wait for the next frame
@wait:  cmp frame
        beq @wait

        lda PAD
        and #%00010000          ; button A
        beq @quiet
        lda #1
@quiet: sta SOUND_CTRL
        jmp main

nmi:    inc frame
irq:    rti

        .segment "VECTORS"
        .word nmi, reset, irq
```

Build it with the linker map of the example game, and run it:

    ca65 mygame/main.asm -o mygame/main.o
    ld65 mygame/main.o -C examples/02-game/game.cfg -o mygame/main.bin
    ./main --bin mygame/main.bin --video

What every program needs:

- the `VECTORS` segment: where to go on NMI, reset and IRQ;
- a stack set up with `ldx #$FF` / `txs`;
- a loop that never ends.

For graphics, turn on tile mode and follow
[examples/02-game](../examples/02-game/game.asm): it loads tiles, moves
sprites, reads the pad, detects collisions and plays sounds.

## 4. An Atari 2600 game

Copy the template and edit the copy:

    mkdir mygame
    cp examples/2600/template.asm mygame/game.asm
    make atari GAME=mygame/game.asm

The template includes [vcs.inc](../examples/2600/vcs.inc), which names the
registers. Its main loop is one TV frame, and must always add up to 262 lines:

| Part | Lines | What to do there |
|------|-------|------------------|
| vertical sync | 3 | nothing |
| vertical blank | 37 | game logic |
| picture | 192 | set the TIA registers, `sta WSYNC` once per line |
| overscan | 30 | more game logic |

Each line lasts 76 CPU cycles. A loop that takes longer silently uses two
lines and the picture rolls on a real TV.

To build without opening the window:

    ca65 -I examples/2600 mygame/game.asm -o mygame/game.o
    ld65 mygame/game.o -C examples/2600/atari2600.cfg -o mygame/game.a26
    ./main --bin mygame/game.a26 --video

The `.a26` extension selects the Atari 2600. A `.bin` needs `--machine 2600`.

`make atari` reloads the window when the built file changes: keep it open and
rebuild into `build/atari.a26` from another terminal.

## 5. Watching memory while you develop

The Atari 2600 has 128 bytes of RAM and 76 cycles per line. The
[monitor](monitor.md) shows where they go. With DASM, ask for a listing and
open the monitor:

    dasm main.asm -f3 -ogame.bin -lgame.lst
    ./main --machine 2600 --bin game.bin --listing game.lst --video --monitor --watch

Keep both windows open: every time you run `dasm` again, the game reloads and
the monitor reads the new listing. Page 7 shows which scanlines are over their
76 cycles, page 3 which variables are written, page 4 how much ROM is left.

## 6. Finding mistakes

    ./main --bin game.bin --frames 60 --shot frame.ppm   # run and save a picture

Both machines stop and report the address on a `JAM` opcode.

On the Atari 2600 the emulator also warns about problems that would only show
on a console, and you can pause (**P**), step a frame (**F**), a line (**G**)
or an instruction (**B**), and print the chip state (**T**). See
[atari2600.md](atari2600.md).
