// timerphase: do two timers with the same prescaler tick together, whenever each was started?
// The DS: yes. ARM7 timers 0 and 1, both dividing by 64 and overflowing at every tick, set their interrupt flags at the same
// time in all 512 rows (456 times neither, 56 times both, never one alone), though timer 1 started 18 cycles later. All timers
// share one prescaler that runs on.
// A row: clear both flags, wait a moment, read both with one word read. Timer 2 / 3 count cycles around it.
// timerphase.csv: clear_before, clear_after, read_before, if_word (bit 3: timer 0, bit 4: timer 1), read_after ...
// timerphase.bin: the same and the header (TpResult in protocol.h).
#include "../common/hwref.h"
#include "protocol.h"
#include <stdio.h>
#include <string.h>
u32 hw_save_bins = 200u << 10;   // without an SD card the .bin goes to the save too
extern u32 hw_quiet(void);
static TpMeta meta __attribute__((aligned(32)));
static TpResult result __attribute__((aligned(32)));
static Mailbox mb;static u32 slots[4];
static u32 reply(void)
{
 u32 value,before=now32();
 while(!mailboxTryRecv(&mb,&value))if(now32()-before>TP_TIMEOUT)return 0x03ffffffu;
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
 hw_init("timerphase v1 - ARM7 timers 0 and 1");
 mailboxPrepare(&mb,slots,4);pxiSetMailbox(TP_CH,&mb);
 pxiSend(TP_CH,TP_PING);
 u32 read=readable(reply(),sizeof meta);
 if(!read)stop("the ARM7 didn't answer");
 armDCacheInvalidate((void*)read,sizeof meta);memcpy(&meta,(void*)read,sizeof meta);
 if(meta.magic!=TP_MAGIC||meta.error||meta.result_bytes!=sizeof result||!readable(meta.result_pointer,sizeof result))stop("wrong answer from the ARM7");
 // both 2D engines blank while measuring
 R_DISPCNT=0x10080;REG32(0x04001000)=0x10080;
 REG16(0x04000180)=0;
 pxiSend(TP_CH,TP_RUN);
 if(hw_quiet())stop("the ARM7 hangs: switch off");
 if(reply()!=meta.result_pointer)stop("wrong answer from the ARM7");
 read=readable(meta.result_pointer,sizeof result);armDCacheInvalidate((void*)read,sizeof result);memcpy(&result,(void*)read,sizeof result);
 if(result.magic!=TP_MAGIC||result.rows!=TP_ROWS)stop("wrong result from the ARM7");
 hw_write("timerphase.bin",&result,sizeof result);
 Buf csv={0},info={0};buf_printf(&csv,"clear_before,clear_after,read_before,if_word,read_after,hi_before,hi_after,guard\n");
 for(unsigned i=0;i<TP_ROWS;i++){u32*w=(u32*)&result.samples[i];for(unsigned j=0;j<8;j++)buf_printf(&csv,j?",%lu":"%lu",w[j]);buf_printf(&csv,"\n");}
 buf_write(&csv,"timerphase.csv");
 buf_printf(&info,"timerphase v1; built " __DATE__ " " __TIME__ "\nerror=%lu cpsr=%08lx\n",result.error,result.cpsr);
 buf_write(&info,"timerphase_info.txt");
 consoleDemoInit();hw_done();
}
