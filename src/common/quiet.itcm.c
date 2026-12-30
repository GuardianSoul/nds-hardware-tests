// Keeps the ARM9 off main RAM while the ARM7 measures: from GO to DONE (IPCSYNC) it runs from ITCM with interrupts
// off and only reads the timers and IPCSYNC. Returns 0, or 1 / 2 when the ARM7 didn't start / didn't end in 2 seconds.
#include "hwref.h"
#define TIMEOUT (2u*33513982u)
static __attribute__((always_inline)) inline u32 clock9(void)
{
 u16 h=REG16(0x04000104),l=REG16(0x04000100),h2=REG16(0x04000104);
 if(h!=h2){l=REG16(0x04000100);h=h2;}return ((u32)h<<16)|l;
}
__attribute__((section(".itcm"),target("arm"),noinline))
u32 hw_quiet(void)
{
 u32 cpsr,masked;
 __asm__ volatile("mrs %0,cpsr\norr %1,%0,#0x80\nmsr cpsr_c,%1":"=&r"(cpsr),"=&r"(masked)::"cc","memory");
 u32 before=clock9(),status=0;
 while((REG16(0x04000180)&15)!=1)if(clock9()-before>TIMEOUT){status=1;goto done;}
 REG16(0x04000180)=1<<8; // GO is issued only after entering quiet ITCM.
 before=clock9();
 while((REG16(0x04000180)&15)!=2)if(clock9()-before>TIMEOUT){status=2;break;}
 REG16(0x04000180)=0;
done:
 __asm__ volatile("msr cpsr_c,%0"::"r"(cpsr):"cc","memory");
 return status;
}
