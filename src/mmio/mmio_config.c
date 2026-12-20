#include "console.h"
#include "mmio.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

MMIODevice mmio_devices[64];
int mmio_device_count = 0;

// Forward declaration of handlers implemented in default_handlers.c
extern void mmio_exit(Word addr, Byte data);
extern Byte get_key(Word addr);
extern void print_char(Word addr, Byte data);
extern void vram_write(Word addr, Byte data);
extern Byte vram_read(Word addr);
extern void gfx_write(Word addr, Byte data);
extern Byte gfx_read(Word addr);

extern Byte mmio_read_default(Word addr);
extern void mmio_write_default(Word addr, Byte data);

static mmio_read_t resolve_read(const char *name) {
    if (strcmp(name, "get_key") == 0) return get_key;
    if (strcmp(name, "vram_read") == 0) return vram_read;
    if (strcmp(name, "gfx_read") == 0) return gfx_read;
    if (strcmp(name, "console_read") == 0) return console_read;
    return mmio_read_default;
}

static mmio_write_t resolve_write(const char *name) {
    if (strcmp(name, "print_char") == 0) return print_char;
    if (strcmp(name, "vram_write") == 0) return vram_write;
    if (strcmp(name, "gfx_write") == 0) return gfx_write;
    if (strcmp(name, "console_write") == 0) return console_write;
    if (strcmp(name, "mmio_exit") == 0) return mmio_exit;
    return mmio_write_default;
}

MMIODevice *mmio_find_device(Word addr) {
    for (int i = 0; i < mmio_device_count; i++)
        if (addr >= mmio_devices[i].start &&
            addr <= mmio_devices[i].end)
            return &mmio_devices[i];
    return NULL;
}

bool mmio_load_config(const char *filename) {
    FILE *f = fopen(filename, "r");
    if (!f) {
        fprintf(stderr, "[MMIO] Config file not found: %s\n", filename);
        return false;
    }

    char line[256];

    while (fgets(line, sizeof(line), f)) {

        if (line[0] == '#' || line[0] == '\n')
            continue;

        MMIODevice dev = {0};

        dev.read  = mmio_read_default;
        dev.write = mmio_write_default;

        char read_handler[32] = {0};
        char write_handler[32] = {0};

        unsigned start_hex = 0;
        unsigned end_hex = 0;
        
        

        int n = sscanf(line,
            "%31s %x %x read=%31s write=%31s",
            dev.name, &start_hex, &end_hex, read_handler, write_handler);
        
        if (n < 3) {
            printf("[MMIO] Invalid line: %s", line);
            continue;
        }
        

        dev.start = (Word)start_hex;
        dev.end   = (Word)end_hex;


        if (strlen(read_handler) > 0 && strcmp(read_handler, "0") != 0)
            dev.read = resolve_read(read_handler);

        if (strlen(write_handler) > 0 && strcmp(write_handler, "0") != 0)
            dev.write = resolve_write(write_handler);

        if (mmio_device_count >= 64) {
            printf("[MMIO] Too many devices, ignoring: %s", line);
            continue;
        }

        mmio_devices[mmio_device_count++] = dev;

        printf("[MMIO] Loaded: %-10s  %04X-%04X\n",
               dev.name, dev.start, dev.end);
    }

    fclose(f);
    return true;
}

void mmio_load_defaults(void) {
    static const MMIODevice defaults[] = {
        { "PRINTCHAR", 0xD000, 0xD000, mmio_read_default, print_char },
        { "KEYBOARD",  0xD001, 0xD001, get_key,           mmio_write_default },
        { "CONSOLE",   REG_PAD, REG_SOUND_CTRL, console_read, console_write },
        { "GFX",       0xD200, 0xDBFF, gfx_read,          gfx_write },
        { "EXIT",      0xD0FF, 0xD0FF, mmio_read_default, mmio_exit },
        { "VRAM",      0xD100, 0xD1FF, vram_read,         vram_write },
    };

    mmio_device_count = 0;
    for (size_t i = 0; i < sizeof defaults / sizeof defaults[0]; i++)
        mmio_devices[mmio_device_count++] = defaults[i];
}
