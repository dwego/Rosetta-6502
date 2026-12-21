#include "cart.h"

#define CART_MAX (512 * 1024)

typedef enum { MAP_PLAIN, MAP_F8, MAP_F6, MAP_F4, MAP_FA, MAP_E0, MAP_3F } Mapper;

static struct
{
  Byte rom[CART_MAX];
  Byte ram[256];
  size_t size;
  Mapper mapper;
  const char *name;
  unsigned ram_size; /* 0, 128 (Superchip) or 256 (FA) */
  unsigned bank;
  unsigned slice[3]; /* E0 */
} cart;

bool
cart_insert (const Byte *image, size_t size, const char *mapper)
{
  static const struct
  {
    const char *name;
    Mapper mapper;
    size_t size;
    unsigned ram;
  } types[] = {
    { "2k", MAP_PLAIN, 2048, 0 }, { "4k", MAP_PLAIN, 4096, 0 },
    { "f8", MAP_F8, 8192, 0 },    { "f6", MAP_F6, 16384, 0 },
    { "f4", MAP_F4, 32768, 0 },   { "f8sc", MAP_F8, 8192, 128 },
    { "f6sc", MAP_F6, 16384, 128 }, { "f4sc", MAP_F4, 32768, 128 },
    { "fa", MAP_FA, 12288, 256 }, { "e0", MAP_E0, 8192, 0 },
    { "3f", MAP_3F, 0, 0 },
  };

  for (size_t i = 0; i < sizeof types / sizeof types[0]; i++)
    {
      bool named = mapper != NULL && strcmp (mapper, types[i].name) == 0;
      bool fits = types[i].size != 0 ? size == types[i].size
                                     : size >= 4096 && size <= CART_MAX
                                           && size % 2048 == 0;

      if (mapper != NULL ? !named : types[i].size != size)
        continue;
      if (!fits)
        break;

      memset (&cart, 0, sizeof cart);
      memcpy (cart.rom, image, size);
      cart.size = size;
      cart.mapper = types[i].mapper;
      cart.ram_size = types[i].ram;
      cart.name = types[i].name;
      /* Banked games start in the last bank. */
      if (cart.mapper == MAP_F8 || cart.mapper == MAP_F6
          || cart.mapper == MAP_F4)
        cart.bank = (unsigned)(size / 4096) - 1;
      if (cart.mapper == MAP_FA)
        cart.bank = 2;
      cart.slice[0] = 4;
      cart.slice[1] = 5;
      cart.slice[2] = 6;
      return true;
    }

  fprintf (stderr, "Unsupported cartridge: %zu bytes, mapper %s\n", size,
           mapper != NULL ? mapper : "automatic");
  return false;
}

static void
hotspot (Word address)
{
  unsigned offset = address & 0x0FFF;
  int bank = -1;

  switch (cart.mapper)
    {
    case MAP_F8: bank = (int)offset - 0x0FF8; break;
    case MAP_F6: bank = (int)offset - 0x0FF6; break;
    case MAP_F4: bank = (int)offset - 0x0FF4; break;
    case MAP_FA: bank = (int)offset - 0x0FF8; break;
    case MAP_E0:
      if (offset >= 0x0FE0 && offset <= 0x0FF7)
        cart.slice[(offset - 0x0FE0) / 8] = offset & 7;
      return;
    default: return;
    }

  int banks = cart.mapper == MAP_F4 ? 8 : (int)(cart.size / 4096);
  if (bank >= 0 && bank < banks)
    cart.bank = (unsigned)bank;
}

Byte
cart_peek (Word address)
{
  unsigned offset = address & 0x0FFF;

  /* Cartridge RAM: written low, read just above. */
  if (cart.ram_size != 0 && offset >= cart.ram_size
      && offset < 2 * cart.ram_size)
    return cart.ram[offset - cart.ram_size];

  switch (cart.mapper)
    {
    case MAP_PLAIN:
      return cart.rom[offset % cart.size];
    case MAP_E0:
      {
        unsigned window = offset / 1024;
        unsigned bank = window < 3 ? cart.slice[window] : 7;
        return cart.rom[bank * 1024 + offset % 1024];
      }
    case MAP_3F:
      if (offset < 2048)
        return cart.rom[cart.bank * 2048 + offset];
      return cart.rom[cart.size - 2048 + offset - 2048];
    default:
      return cart.rom[cart.bank * 4096 + offset];
    }
}

Byte
cart_read (Word address)
{
  hotspot (address);
  return cart_peek (address);
}

bool
cart_write (Word address, Byte data)
{
  unsigned offset = address & 0x0FFF;

  if (offset < cart.ram_size)
    {
      cart.ram[offset] = data;
      return true;
    }

  unsigned before = cart.bank + cart.slice[0] + cart.slice[1] * 8
                    + cart.slice[2] * 64;
  hotspot (address);
  return before
         != cart.bank + cart.slice[0] + cart.slice[1] * 8 + cart.slice[2] * 64
         || (cart.mapper != MAP_PLAIN && offset >= 0x0FE0 && offset <= 0x0FFB);
}

void
cart_snoop_write (Word address, Byte data)
{
  if (cart.mapper == MAP_3F && address <= 0x003F)
    cart.bank = data % (cart.size / 2048);
}

int
cart_bank (void)
{
  return (int)cart.bank;
}

void
cart_layout (CartLayout *layout)
{
  *layout = (CartLayout){ .mapper = cart.name != NULL ? cart.name : "none",
                          .bank_size = 4096,
                          .ram_size = cart.ram_size,
                          .hotspots_every_bank = true };

  switch (cart.mapper)
    {
    case MAP_PLAIN:
      layout->bank_size = (unsigned)cart.size;
      break;
    case MAP_F8:
      layout->hotspot_first = 0x0FF8;
      layout->hotspot_count = 2;
      break;
    case MAP_F6:
      layout->hotspot_first = 0x0FF6;
      layout->hotspot_count = 4;
      break;
    case MAP_F4:
      layout->hotspot_first = 0x0FF4;
      layout->hotspot_count = 8;
      break;
    case MAP_FA:
      layout->hotspot_first = 0x0FF8;
      layout->hotspot_count = 3;
      break;
    case MAP_E0:
      layout->bank_size = 1024;
      layout->hotspot_first = 0x0FE0;
      layout->hotspot_count = 24;
      layout->hotspots_every_bank = false;
      break;
    case MAP_3F:
      layout->bank_size = 2048;
      break;
    }

  layout->banks = layout->bank_size != 0
                      ? (unsigned)(cart.size / layout->bank_size)
                      : 0;
}

bool
cart_bank_mapped (unsigned bank)
{
  unsigned last = (unsigned)(cart.size / 1024) - 1;

  switch (cart.mapper)
    {
    case MAP_PLAIN:
      return bank == 0;
    case MAP_E0:
      return bank == cart.slice[0] || bank == cart.slice[1]
             || bank == cart.slice[2] || bank == last;
    case MAP_3F:
      return bank == cart.bank || bank == cart.size / 2048 - 1;
    default:
      return bank == cart.bank;
    }
}

const Byte *
cart_image (size_t *size)
{
  *size = cart.size;
  return cart.rom;
}
