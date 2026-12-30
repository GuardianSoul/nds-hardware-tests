// iophase: how many cycles apart do two I/O accesses of the ARM9 take effect?
// The DS: two reads of a running timer 4 cycles, a read and the write that stops the timer 5, always, whatever stands
// between.
// Code in ITCM, interrupts off, timer 2 at one tick a cycle: read, MOV, read, (MOV), write 0 to the control, read the stopped count
// twice. Four cases (a MOV before the first read or not, one more before the write or not), 16 times each.
// iophase_caseN.csv: r0, r1 the two reads, r2, r3 the stopped count. r1 - r0 = 4, r2 - r1 = 5.
#include "../common/hwref.h"
#include <stdio.h>
#include <string.h>
#define REPS 16
static u32 code[96] __attribute__((section(".itcm"),aligned(32)));
typedef struct { u32 r[4], timer; } Context;
static Context ctx DTCM_BSS __attribute__((aligned(32)));
static u32 hash(const void *p,unsigned n) {
    const u8 *s=p;u32 h=2166136261u;
    while(n--) {h^=*s++;h*=16777619u;}return h;
}
static unsigned generate(unsigned prefix,unsigned gap,unsigned *first,unsigned *last) {
    unsigned n=0;
#define E(w) code[n++]=(w)
    E(0xe92d40f0); // push {r4-r7,lr}
    E(0xe1a07000); // mov r7,r0: output DTCM pointer
    E(0xe5904010); // ldr r4,[r0,#16]: timer-low pointer
    E(0xe3a05000); // mov r5,#0: independent stop value
    for(unsigned i=0;i<64;i++) E(0xe1a08008); // settle startup before measured leaf
    *first=n;
    if(prefix) E(0xe1a08008);
    E(0xe1d400b0); // LDRH r0,[r4] count
    E(0xe1a08008); // independent MOV r8,r8 (ARMv5 NOP r0,r0 would load-use r0)
    E(0xe1d410b0); // LDRH r1,[r4] count
    if(gap) E(0xe1a08008);
    E(0xe1c450b2); // STRH r5,[r4,#2] stop; no dependency on r0/r1
    E(0xe1d420b0); // LDRH r2,[r4] stopped count
    E(0xe1d430b0); // LDRH r3,[r4] stopped count, as a check
    *last=n;
    E(0xe887000f); // stmia r7,{r0-r3}: result after the leaf
    E(0xe8bd40f0); E(0xe12fff1e); // restore; bx lr
#undef E
    return n;
}
static __attribute__((target("arm"),noinline)) u32 cpsr(void) {u32 x;__asm__ volatile("mrs %0,cpsr":"=r"(x));return x;}
int main(void)
{
    hw_init("iophase v2 - ARM9 I/O accesses");
    for(unsigned id=0;id<4;id++) {
        unsigned gap=id/2,prefix=id%2,first,last;generate(prefix,gap,&first,&last);
        Buf csv={0};
        buf_printf(&csv,"case,prefix,gap,rep,r0,r1,r2,r3,irq_masked,timeout,control_before,control_after,cpsr,checksum,restore_ok\n");
        for(unsigned rep=0;rep<REPS;rep++) {
            // timer 2 is calico's: saved and put back
            ArmIrqState st=armIrqLockByPsr();
            u16 tc=REG16(0x0400010a),tv=REG16(0x04000108);
            u32 disp=R_DISPCNT;u16 bg=REG16(0x04000008),ds=REG16(0x04000004)&0xfff8;
            REG16(0x0400010a)=0;REG16(0x04000108)=0;REG16(0x0400010a)=0x80;
            u16 cb=REG16(0x0400010a);u32 ps=cpsr();
            memset(&ctx,0,sizeof(ctx));ctx.timer=0x04000108;
            ((void(*)(Context*))code)(&ctx);
            u16 ca=REG16(0x0400010a);
            REG16(0x0400010a)=0;REG16(0x04000108)=tv;REG16(0x0400010a)=tc;
            u16 tc2=REG16(0x0400010a),bg2=REG16(0x04000008),ds2=REG16(0x04000004)&0xfff8;u32 disp2=R_DISPCNT;
            bool restored=tc2==tc&&bg2==bg&&ds2==ds&&disp2==disp;
            armIrqUnlockByPsr(st);
            buf_printf(&csv,"%u,%u,%u,%u,0x%04lx,0x%04lx,0x%04lx,0x%04lx,%u,0,0x%04x,0x%04x,0x%08lx,0x%08lx,%u\n",id,prefix,gap,rep,ctx.r[0],ctx.r[1],ctx.r[2],ctx.r[3],!!(ps&0x80),cb,ca,ps,hash(ctx.r,16),restored);
        }
        char name[64];snprintf(name,sizeof name,"iophase_case%u.csv",id);buf_write(&csv,name);
    }
    hw_done();
}
