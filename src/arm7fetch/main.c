// arm7fetch: what does it cost the ARM7 to fetch its code from main RAM, straight on and at a branch, by alignment and
// distance?
// The DS, in ARM7 cycles: a one-cycle instruction 2.23 (2.34 when the loop starts 12 bytes into a 16-byte block); a taken branch
// 13.2 to 20.3: 14.1 to the next word, 13.2 to 16 or 32 bytes on, and 16.8 / 20.3 there when it starts at offset 12. A round of
// 2 or 3 branches that jump to each other: 30 and 43. In private WRAM: 1.06, 3.06, 8 and 11.
// 18 kernels, each in private WRAM (region 0) and copied to main RAM (region 1); 4 and 16 loops, 5 times each after a
// warm-up. Cycles an operation = (least ticks of 16 loops - least ticks of 4) / 768; for a ring that is a whole round, its
// SUBS and ADD included.
// arm7fetch_v1.csv; arm7fetch_v1_progress.txt: a step that hangs is skipped at the next start.
#include "../common/hwref.h"
#include "protocol.h"
#include "kernels.h"
#include <stdio.h>
#include <string.h>
extern u32 hw_quiet(void);
static AfResult result __attribute__((aligned(32)));
static Mailbox mb;static u32 slots[4];
static u32 reply(void)
{
 u32 value,before=now32();
 while(!mailboxTryRecv(&mb,&value))if(now32()-before>AF_TIMEOUT)return 0x03ffffffu;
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
 hw_init("arm7fetch v1 - ARM7 code in main RAM");
 mailboxPrepare(&mb,slots,4);pxiSetMailbox(AF_CH,&mb);
 pxiSend(AF_CH,AF_PING);
 u32 pointer=reply(),read=readable(pointer,sizeof result);
 if(!read)stop("the ARM7 didn't answer");
 Buf info={0};buf_printf(&info,"arm7fetch v1; built " __DATE__ " " __TIME__ "\n");
 buf_write(&info,"arm7fetch_v1_info.txt");
 hw_csv_header("arm7fetch_v1.csv","case_id,name,kind,offset,stride,nodes,region,rep,loops,ticks,warm_checksum,checksum,checksum_per_loop,start_line,end_line,entry,body,end,error\n");
 // both 2D engines blank while measuring
 R_DISPCNT=0x10080;REG32(0x04001000)=0x10080;
 for(u32 id=0;id<AF_CASES;id++)for(u32 region=0;region<2;region++){
  char key[40];snprintf(key,sizeof key,"k%02lu_r%lu",(unsigned long)id,(unsigned long)region);
  if(!hw_step_begin("arm7fetch_v1_progress.txt",key))continue;
  u32 stale;while(mailboxTryRecv(&mb,&stale)){}
  REG16(0x04000180)=0;
  pxiSend(AF_CH,AF_RUN|(id<<8)|(region<<16));
  if(hw_quiet())stop("the ARM7 hangs: switch off, start again");
  if(reply()!=pointer)stop("wrong answer from the ARM7");
  armDCacheInvalidate((void*)read,sizeof result);
  memcpy(&result,(const void*)read,sizeof result);
  if(result.magic!=AF_MAGIC||result.case_id!=id||result.region!=region)stop("wrong result from the ARM7");
  Buf csv={0};
  for(u32 rep=0;rep<AF_REPS;rep++)for(u32 length=0;length<2;length++){
   const AfSample* s=&result.samples[rep][length];
   buf_printf(&csv,"%lu,%s,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%08lx,%08lx,%08lx,%lu\n",
    (unsigned long)id,result.name,(unsigned long)result.kind,(unsigned long)result.offset,(unsigned long)result.stride,(unsigned long)result.nodes,
    (unsigned long)region,(unsigned long)rep,(unsigned long)s->loops,(unsigned long)s->ticks,(unsigned long)s->warm_checksum,
    (unsigned long)s->checksum,(unsigned long)result.checksum_per_loop,(unsigned long)s->start_line,(unsigned long)s->end_line,
    (unsigned long)result.entry,(unsigned long)result.body,(unsigned long)result.end,(unsigned long)result.error);
  }
  if(buf_append(&csv,"arm7fetch_v1.csv")&&!result.error)hw_step_done("arm7fetch_v1_progress.txt",key);
 }
 consoleDemoInit();hw_done();
}
