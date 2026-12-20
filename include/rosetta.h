#ifndef ROSETTA_H
#define ROSETTA_H

#include "config.h"
#include "mem6502.h"

typedef struct
{
  const char *bin_file;
  const char *mmio_file; /* NULL: built-in map */
  Word load_addr;
  bool load_addr_given;
  double mhz;
} RosettaOptions;

bool rosetta_start (const RosettaOptions *options);
MEM6502 rosetta_memory (void);
void rosetta_stop (void);

#endif /* ROSETTA_H */
