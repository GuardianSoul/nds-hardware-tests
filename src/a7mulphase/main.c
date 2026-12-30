// a7mulphase: how long does the ARM7's MUL take, by the size of the multiplier (Rs)?
// The DS, in ARM7 cycles: from private WRAM 2.06, 3.06, 4.06 and 5.06 for 1, 2, 3 and 4 bytes that count (Rs 7F, 7FFF,
// 7FFFFF, 7FFFFFFF); from main RAM 9.23 for the first three and 10.23 for the last.
// The same 64 MULs and a SUBS / BNE a loop, in private WRAM (region 0) and copied to main RAM (region 1); 4 and 16 loops, 5
// times each after a warm-up. Cycles a MUL = (ticks of 16 loops - ticks of 4) / 768. Registers are checked (error = 0).
// a7mulphase_v1.csv; a7mulphase_v1_progress.txt: a step that hangs is skipped at the next start.
#include "../common/hwref.h"
#include "protocol.h"
#include <stdio.h>
#include <string.h>
extern u32 hw_quiet(void);
static MpResult result __attribute__((aligned(32)));
#define CSV_HEADER "case_id,rs_hex,region,rep,loops,ticks,warm_value,value,warm_checksum,checksum,start_line,end_line,entry,body,end,error\n"
static Mailbox mb;static u32 slots[4];
static u32 reply(void)
{
 u32 value,before=now32();
 while(!mailboxTryRecv(&mb,&value))if(now32()-before>MP_TIMEOUT)return 0x03ffffffu;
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
int main(void)
{
 hw_init("a7mulphase v1 - ARM7 MUL");
 mailboxPrepare(&mb,slots,4);pxiSetMailbox(MP_CH,&mb);
 pxiSend(MP_CH,MP_PING);
 u32 pointer=reply(),read=readable(pointer,sizeof result);
 if(!read)stop("the ARM7 didn't answer");
 Buf info={0};buf_printf(&info,"a7mulphase v1; built " __DATE__ " " __TIME__ "\n");
 buf_write(&info,"a7mulphase_v1_info.txt");
 // both 2D engines blank while measuring
 R_DISPCNT=0x10080;REG32(0x04001000)=0x10080;
 hw_csv_header("a7mulphase_v1.csv",CSV_HEADER);
 for(u32 id=0;id<MP_CASES;id++)for(u32 region=0;region<2;region++){
  char key[32];snprintf(key,sizeof key,"k%02lu_r%lu",(unsigned long)id,(unsigned long)region);
  if(!hw_step_begin("a7mulphase_v1_progress.txt",key))continue;
  u32 stale;while(mailboxTryRecv(&mb,&stale)){}
  REG16(0x04000180)=0;
  pxiSend(MP_CH,MP_RUN|(id<<8)|(region<<16));
  if(hw_quiet())stop("the ARM7 hangs: switch off, start again");
  if(reply()!=pointer)stop("wrong answer from the ARM7");
  armDCacheInvalidate((void*)read,sizeof result);memcpy(&result,(void*)read,sizeof result);
  if(result.magic!=MP_MAGIC||result.case_id!=id||result.region!=region)stop("wrong result from the ARM7");
  Buf csv={0};
  for(u32 rep=0;rep<MP_REPS;rep++)for(u32 length=0;length<2;length++){
   const MpSample* s=&result.samples[rep][length];
   buf_printf(&csv,"%lu,%08lx,%lu,%lu,%lu,%lu,%lu,%lu,%08lx,%08lx,%lu,%lu,%08lx,%08lx,%08lx,%lu\n",
    (unsigned long)id,(unsigned long)result.rs,(unsigned long)region,(unsigned long)rep,(unsigned long)s->loops,(unsigned long)s->ticks,
    (unsigned long)s->warm_value,(unsigned long)s->value,(unsigned long)s->warm_checksum,(unsigned long)s->checksum,
    (unsigned long)s->start_line,(unsigned long)s->end_line,(unsigned long)result.entry,(unsigned long)result.body,(unsigned long)result.end,(unsigned long)result.error);
  }
  if(buf_append(&csv,"a7mulphase_v1.csv")&&!result.error)hw_step_done("a7mulphase_v1_progress.txt",key);
 }
 consoleDemoInit();hw_done();
}
