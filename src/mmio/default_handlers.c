#include "keyboard.h"
#include "mmio.h"
#include "video.h"
#include <stdio.h>

Byte mmio_read_default(Word addr) {
    printf("[MMIO READ] %04X -> default\n", addr);
    return 0;
}

void mmio_write_default(Word addr, Byte data) {
    printf("[MMIO WRITE] %04X <= %02X (default)\n", addr, data);
}

/* --- Example handlers --- */

int mmio_exit_requested = 0;
Byte mmio_exit_code = 0;

void mmio_exit(Word addr, Byte data) {
    (void)addr;
    mmio_exit_code = data;
    mmio_exit_requested = 1;
    printf("[EXIT] requested (code=%02X)\n", data);
    fflush(stdout);
}

/* --- Keyboard --- */

static Byte key_queue[32];
static unsigned key_head = 0;
static unsigned key_tail = 0;
static bool use_queue = false;

void keyboard_use_queue(void) {
    use_queue = true;
}

void keyboard_push(Byte key) {
    if (key_tail - key_head < sizeof key_queue)
        key_queue[key_tail++ % sizeof key_queue] = key;
}

/* Returns 0 when there is no key. */
Byte get_key(Word addr) {
    (void)addr;

    if (use_queue)
        return key_head == key_tail ? 0 : key_queue[key_head++ % sizeof key_queue];

    int c = getchar();
    return c == EOF ? 0 : (Byte)c;
}

void print_char(Word addr, Byte data) {
    (void)addr;
    putchar(data);
    fflush(stdout);
}

/* --- Video memory --- */

void vram_write(Word addr, Byte data) {
    Word offset = (Word)(addr - VRAM_BASE);
    if (offset < sizeof video_ram)
        video_ram[offset] = data;
}

Byte vram_read(Word addr) {
    Word offset = (Word)(addr - VRAM_BASE);
    return offset < sizeof video_ram ? video_ram[offset] : 0;
}

void gfx_write(Word addr, Byte data) {
    Word offset = (Word)(addr - SPRITE_BASE);
    if (offset < sizeof gfx_ram)
        gfx_ram[offset] = data;
}

Byte gfx_read(Word addr) {
    Word offset = (Word)(addr - SPRITE_BASE);
    return offset < sizeof gfx_ram ? gfx_ram[offset] : 0;
}
