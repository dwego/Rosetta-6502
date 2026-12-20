# Rosetta-6502 hardware reference

Built-in map, used when `--mmio` is not given. A custom map replaces it
entirely, so it must list every device the firmware uses.

## Memory

| Range         | Contents |
|---------------|----------|
| `$0000-$CFFF` | RAM (`$C800-$CFFF` is the charset) |
| `$D000-$DFFF` | Devices |
| `$E000-$FFFF` | ROM, read-only, with the vectors at `$FFFA` |

Images up to 8 KiB load at `$E000`. Larger images load so that they end at
`$FFFF`; bytes that fall in `$D000-$DFFF` are hidden behind the devices.

## Registers

| Address | Access | Meaning |
|---------|--------|---------|
| `$D000` | write  | Print a character to the terminal |
| `$D001` | read   | Next typed character, 0 if none |
| `$D002` | read   | Keys held: 0 up, 1 down, 2 left, 3 right, 4 A, 5 B, 6 start, 7 select |
| `$D003` | read   | Random byte (same sequence on every run) |
| `$D004` | read   | Frame counter, 60 per second, wraps at 256 |
| `$D005` | r/w    | bit 0: NMI at each frame; bit 1: tile mode |
| `$D006` | r/w    | Tone frequency in Hz, low byte |
| `$D007` | r/w    | Tone frequency in Hz, high byte |
| `$D008` | r/w    | bit 0: tone on |
| `$D0FF` | write  | Exit; the value is the process exit status |

Keys: arrows or WASD; A is Z or space; B is X; start is Enter; select is
right Shift. Esc closes the window.

## Video

The screen is 256x240.

**Text mode** (default): 16x16 ASCII characters at `$D100-$D1FF`.

**Tile mode** (`$D005` bit 1):

- `$D400-$D7BF` tilemap, 32x30, one tile number per cell
- `$D800-$DBBF` colours, one byte per cell: low nibble ink, high nibble
  background; `$00` means white on black
- `$C800-$CFFF` charset, 256 tiles of 8 bytes, one bit per pixel, bit 7 left.
  If the image leaves this area zeroed, an ASCII font is installed, so tile
  numbers 33-126 show text
- `$D200-$D2FF` 64 sprites of 4 bytes: **y, tile, attributes, x**.
  Attributes: bits 0-3 colour, bit 5 flip horizontally, bit 6 flip
  vertically, bit 7 enabled. Zero bits are transparent; sprite 0 is on top

Colours: 0 black, 1 white, 2 red, 3 green, 4 blue, 5 yellow, 6 cyan,
7 magenta, 8 orange, 9 brown, 10 pink, 11 dark grey, 12 grey, 13 light grey,
14 dark green, 15 navy.

## Frame timing

At 1 MHz (default) there are about 16,600 cycles per frame; `--mhz` raises it.
Enable the NMI, set a flag in the handler, and update the game once per flag.
The screen is drawn when the frame's cycles run out, so do video writes early.

## Testing without a window

    ./main --bin game.bin --frames 120 --shot frame.ppm
