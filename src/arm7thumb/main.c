// arm7thumb: what do Thumb instructions cost on the ARM7, and does a timer's prescaler start over when the timer starts?
// The DS, from private WRAM: an ADD 1.08 cycles; a taken branch and every one-word load or store (SP, PC and register
// offsets, halfwords, STMIA of one register) 3.08. The loop's own 0.08 is in both.
// Cases 0 to 8: 64 instructions a loop, 4 and 16 loops, 5 times each: cycles = (ticks of 16 loops - ticks of 4) / 768.
// Case 9, the timers: the prescaler (64, 256, 1024) runs on, whatever the timer does: the first overflow comes a different time
// after each start. A new reload value written while the timer runs leaves the count alone. mode 0: start TM2; 1: write its
// reload value while it runs; 2: start TM3 after TM2. 32 delays each; the overflow lies between prev and event.
// arm7thumb_caseN.csv; arm7thumb_progress.txt: a step that hangs is skipped at the next start.
#include "../common/hwref.h"
#include "protocol.h"
#include <stdio.h>
#include <string.h>
extern u32 hw_quiet(void);
static AtMeta meta __attribute__((aligned(32)));
static union {AtResult thumb;AtTimerResult timer;} result __attribute__((aligned(32)));
static const char* names[]={"alu","branch","ldr_sp","str_sp","ldr_pc","str_reg","ldrh","strh","stm1","timer_bank"};
static Mailbox mb;static u32 slots[4];
static u32 reply(void)
{
 u32 value,before=now32();
 while(!mailboxTryRecv(&mb,&value))if(now32()-before>AT_TIMEOUT)return 0x03ffffffu;
 return value;
}
// the ARM7's pointer to main RAM as the address the ARM9's MPU allows, or 0
static u32 readable(u32 p,u32 bytes)
{
 if((p>>24)!=2||(p&31))return 0;
 p=(p&0x003fffff)|0x02000000;
 return p+bytes<=0x02400000?p:0;
}
static void stop(const char* why) __attribute__((noreturn));
static void stop(const char* why){consoleDemoInit();hw_status("%s",why);hw_done();}
static bool save_case(unsigned id)
{
 char name[64];Buf csv={0};
 if(id<AT_CASES){
  AtResult*t=&result.thumb;
  buf_printf(&csv,"case,rep,loops,ticks,warm_return,returned,scratch_fnv,sp_before,sp_after,cpsr,r0,r1,r2,r3,r4,r5,r6,error\n");
  for(unsigned r=0;r<AT_REPS;r++)for(unsigned l=0;l<2;l++){
   AtSample*s=&t->samples[r][l];buf_printf(&csv,"%u,%u,%lu,%lu,%08lx,%08lx,%08lx,%08lx,%08lx,%08lx",id,r,(unsigned long)s->loops,(unsigned long)s->ticks,(unsigned long)s->warm_return,(unsigned long)s->returned,(unsigned long)s->scratch_fnv,(unsigned long)s->sp_before,(unsigned long)s->sp_after,(unsigned long)s->cpsr);
   for(unsigned reg=0;reg<7;reg++)buf_printf(&csv,",%08lx",(unsigned long)s->signature[reg]);
   buf_printf(&csv,",%lu\n",(unsigned long)s->error);
  }
 }else{
  AtTimerResult*t=&result.timer;
  buf_printf(&csv,"case,mode,prescaler,delay,cpsr,before2,after2,before_action,after_action,count_before,count_after,count_after2,if_before,prev2,event2,prev3,event3,if_after,control2,control3,error,stopped2a,stopped2b,stopped3a,stopped3b\n");
  for(unsigned row=0;row<t->rows;row++){u32*w=(u32*)&t->samples[row];buf_printf(&csv,"%u",id);for(unsigned col=0;col<24;col++)buf_printf(&csv,",%lu",(unsigned long)w[col]);buf_printf(&csv,"\n");}
 }
 snprintf(name,sizeof name,"arm7thumb_case%u.csv",id);
 return buf_write(&csv,name);
}
int main(void)
{
 hw_init("arm7thumb v1 - ARM7 Thumb and timers");
 mailboxPrepare(&mb,slots,4);pxiSetMailbox(AT_CH,&mb);
 pxiSend(AT_CH,AT_PING);
 u32 read=readable(reply(),sizeof meta);
 if(!read)stop("the ARM7 didn't answer");
 armDCacheInvalidate((void*)read,sizeof meta);memcpy(&meta,(void*)read,sizeof meta);
 if(meta.magic!=AT_MAGIC||meta.error||!readable(meta.result_pointer,sizeof(AtResult))||!readable(meta.timer_result_pointer,sizeof(AtTimerResult)))stop("wrong answer from the ARM7");
 Buf info={0};buf_printf(&info,"arm7thumb v1; built " __DATE__ " " __TIME__ "\n");
 for(unsigned id=0;id<AT_TOTAL_CASES;id++)buf_printf(&info,"case %u %s\n",id,names[id]);
 buf_write(&info,"arm7thumb_info.txt");
 // both 2D engines blank while measuring
 R_DISPCNT=0x10080;REG32(0x04001000)=0x10080;
 for(unsigned id=0;id<AT_TOTAL_CASES;id++){
  char key[8];snprintf(key,sizeof key,"%u",id);
  if(!hw_step_begin("arm7thumb_progress.txt",key))continue;
  u32 stale;while(mailboxTryRecv(&mb,&stale)){}
  REG16(0x04000180)=0;
  pxiSend(AT_CH,AT_RUN|(id<<8));
  if(hw_quiet())stop("the ARM7 hangs: switch off, start again");
  u32 expected=id<AT_CASES?meta.result_pointer:meta.timer_result_pointer;
  unsigned bytes=id<AT_CASES?sizeof(AtResult):sizeof(AtTimerResult);
  if(reply()!=expected)stop("wrong answer from the ARM7");
  read=readable(expected,bytes);armDCacheInvalidate((void*)read,bytes);memcpy(&result,(void*)read,bytes);
  if(result.thumb.magic!=AT_MAGIC||result.thumb.id!=id)stop("wrong result from the ARM7");
  if(save_case(id)&&!result.thumb.error)hw_step_done("arm7thumb_progress.txt",key);
 }
 consoleDemoInit();hw_done();
}
