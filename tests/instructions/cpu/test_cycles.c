#include "test_regressions.h"
#include "test_config.h"

#include <stdio.h>

/* Cycle count of every documented opcode. '+' = one more on page cross. */
static const char *cycle_table = "00:7 01:6 05:3 06:5 08:3 09:2 0A:2 0D:4 0E:6 10:2 11:5+ 15:4 16:6 18:2 19:4+ 1D:4+ 1E:7 20:6 21:6 24:3 25:3 26:5 28:4 29:2 2A:2 2C:4 2D:4 2E:6 30:2 31:5+ 35:4 36:6 38:2 39:4+ 3D:4+ 3E:7 40:6 41:6 45:3 46:5 48:3 49:2 4A:2 4C:3 4D:4 4E:6 50:2 51:5+ 55:4 56:6 58:2 59:4+ 5D:4+ 5E:7 60:6 61:6 65:3 66:5 68:4 69:2 6A:2 6C:5 6D:4 6E:6 70:2 71:5+ 75:4 76:6 78:2 79:4+ 7D:4+ 7E:7 81:6 84:3 85:3 86:3 88:2 8A:2 8C:4 8D:4 8E:4 90:2 91:6 94:4 95:4 96:4 98:2 99:5 9A:2 9D:5 A0:2 A1:6 A2:2 A4:3 A5:3 A6:3 A8:2 A9:2 AA:2 AC:4 AD:4 AE:4 B0:2 B1:5+ B4:4 B5:4 B6:4 B8:2 B9:4+ BA:2 BC:4+ BD:4+ BE:4+ C0:2 C1:6 C4:3 C5:3 C6:5 C8:2 C9:2 CA:2 CC:4 CD:4 CE:6 D0:2 D1:5+ D5:4 D6:6 D8:2 D9:4+ DD:4+ DE:7 E0:2 E1:6 E4:3 E5:3 E6:5 E8:2 E9:2 EA:2 EC:4 ED:4 EE:6 F0:2 F1:5+ F5:4 F6:6 F8:2 F9:4+ FD:4+ FE:7";

static void
test_opcode_cycles (void)
{
 int count = 0;
 const char *p = cycle_table;
 while(*p){ unsigned op; int cy,len; sscanf(p,"%x:%d%n",&op,&cy,&len); p+=len; int plus=*p=='+'; if(plus)p++; while(*p==' ')p++; count++;
  for(int cross=0;cross<2;cross++){ memset (&cpu, 0, sizeof cpu); memset(mem.Data,0,65536); cpu.SP=0xF0; cpu.PC=0x200; cpu.X=cpu.Y=cross?0xFF:0;
   int branch=(op&0x1F)==0x10; if(branch){ /* not taken */ cpu.Flag.N=cpu.Flag.V=cpu.Flag.C=cpu.Flag.Z=!((op>>5)&1); if(cross)continue; }
   mem.Data[0x200]=op; mem.Data[0x201]=0x80; mem.Data[0x202]=0x03; mem.Data[0x80]=0x80; mem.Data[0x81]=0x03; mem.Data[0x7F]=0x80; mem.Data[0]=0x03;
   total_cycles_executed=0; char message[32]; snprintf (message, sizeof message, "opcode %02X cross=%d", op, cross);
   TEST_ASSERT_TRUE_MESSAGE (run_cpu_instruction (&bus, &mem, &cpu), message); int want=cy+(cross&&plus);
   TEST_ASSERT_EQUAL_UINT64_MESSAGE (want, total_cycles_executed, message);
  }
 }
 TEST_ASSERT_EQUAL_INT (151, count);
}

void
test_all_cycles (void)
{
  RUN_TEST (test_opcode_cycles);
}
