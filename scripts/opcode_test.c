#include "cpu_exec.h"
#include "opcodes.h"
void cpu_read(Bus6502*b,const MEM6502*m,Word a){b->data=m->Data[a];}
void cpu_write(Bus6502*b,MEM6502*m,Word a,Byte d){b->data=d;m->Data[a]=d;}
static int rd(void){int v; if(scanf("%d",&v)!=1) exit(2); return v;}
int main(void){ static Byte ram[65536]; MEM6502 m={ram}; Bus6502 b={0}; int op; static int bad[256],tot[256],badc[256]; static char why[256][200];
 while(scanf("%d",&op)==1){ CPU6502 c={0}; c.PC=rd(); c.SP=rd(); c.A=rd(); c.X=rd(); c.Y=rd(); c.PS=rd(); int n=rd(); int ad[32]; for(int i=0;i<n;i++){int a=rd(),v=rd(); ram[a]=v; ad[i]=a;}
  int pc=rd(),s=rd(),a=rd(),x=rd(),y=rd(),p=rd(),k=rd(); int fa[32],fv[32]; for(int i=0;i<k;i++){fa[i]=rd(); fv[i]=rd();} int cy=rd();
  if(strcmp(opcode_table[op].name,"jam")==0) continue; tot[op]++; total_cycles_executed=0; run_cpu_instruction(&b,&m,&c);
  int ok=c.PC==pc&&c.SP==s&&c.A==a&&c.X==x&&c.Y==y&&(c.PS&0xCF)==(p&0xCF); for(int i=0;i<k;i++) if(ram[fa[i]]!=fv[i]) ok=0;
  if(!ok){ bad[op]++; snprintf(why[op],200,"PC %d/%d S %d/%d A %02X/%02X X %02X/%02X Y %02X/%02X P %02X/%02X",c.PC,pc,c.SP,s,c.A,a,c.X,x,c.Y,y,c.PS,p); }
  if((int)total_cycles_executed!=cy) badc[op]++;
  for(int i=0;i<n;i++) ram[ad[i]]=0; for(int i=0;i<k;i++) ram[fa[i]]=0; }
 int ops=0,cases=0,fail=0; for(int i=0;i<256;i++){ if(!tot[i])continue; ops++; cases+=tot[i]; if(bad[i]||badc[i]){fail++; printf("%02X %s state=%d cycles=%d/%d %s\n",i,opcode_table[i].name,bad[i],badc[i],tot[i],why[i]);} }
 printf("%d opcodes, %d cases, %d opcodes failing\n",ops,cases,fail); return fail != 0; }
