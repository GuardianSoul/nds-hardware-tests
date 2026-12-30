// soundlabels: does the sound capture see a channel at the same time directly and through the mixer?
// The DS: yes, within one cycle. And two channels started 366 to 452 cycles apart come out 2 capture samples (of 254 cycles)
// apart.
// Channels 0 and 2 (timer 512, loops) play staircases with different steps (64 and 1024), so a sample tells the channel
// and the step. Both capture units take a sample every 254 cycles: unit 1 the mixer, unit 0 channel 0 itself; in case 1 unit 0
// changes over to the mixer for the middle third, in case 0 it stays on the channel.
// soundlabels_caseN_cap0.bin, _cap1.bin: the captures of units 0 and 1, 8,192 samples each. _events.csv: when each register
// was written, in cycles (before, after).
#include "../common/hwref.h"
#include "protocol.h"
#include <stdio.h>
#include <string.h>
u32 hw_save_bins = 200u << 10;   // without an SD card the captures go to the save too
extern u32 hw_quiet(void);
static SlMeta meta __attribute__((aligned(32)));
static SlResult result __attribute__((aligned(32)));
static Mailbox mb;static u32 slots[4];
static u32 reply(void)
{
 u32 value,before=now32();
 while(!mailboxTryRecv(&mb,&value))if(now32()-before>SL_REPLY_TIMEOUT)return 0x03ffffffu;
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
static void event(Buf*b,const char*name,SlEvent*e){buf_printf(b,"%s,%lu,%lu,%08lx,%08lx\n",name,e->before,e->after,e->written,e->readback);}
int main(void)
{
 hw_init("soundlabels v1 - capture of a channel and of the mixer");
 mailboxPrepare(&mb,slots,4);pxiSetMailbox(SL_CH,&mb);
 pxiSend(SL_CH,SL_PING);
 u32 read=readable(reply(),sizeof meta);
 if(!read)stop("the ARM7 didn't answer");
 armDCacheInvalidate((void*)read,sizeof meta);memcpy(&meta,(void*)read,sizeof meta);
 if(meta.magic!=SL_MAGIC||meta.error||meta.result_bytes!=sizeof result||!readable(meta.result_pointer,sizeof result))stop("wrong answer from the ARM7");
 // both 2D engines blank while measuring
 R_DISPCNT=0x10080;REG32(0x04001000)=0x10080;
 Buf info={0};buf_printf(&info,"soundlabels v1; built " __DATE__ " " __TIME__ "\n");
 for(unsigned c=0;c<2;c++){
  REG16(0x04000180)=0;
  pxiSend(SL_CH,SL_RUN|c);
  if(hw_quiet())stop("the ARM7 hangs: switch off");
  if(reply()!=meta.result_pointer)stop("wrong answer from the ARM7");
  read=readable(meta.result_pointer,sizeof result);armDCacheInvalidate((void*)read,sizeof result);memcpy(&result,(void*)read,sizeof result);
  if(result.magic!=SL_MAGIC||result.condition!=c||result.samples!=SL_SAMPLES)stop("wrong result from the ARM7");
  Buf csv={0};buf_printf(&csv,"event,before,after,written,readback\n");event(&csv,"clock1",&result.clocks[0]);event(&csv,"clock3",&result.clocks[1]);event(&csv,"capture",&result.capture);event(&csv,"voice0",&result.voices[0]);event(&csv,"voice2",&result.voices[1]);event(&csv,"switch0",&result.switches[0]);event(&csv,"switch1",&result.switches[1]);event(&csv,"completion",&result.completion);
  buf_printf(&info,"case %u: error=%lu epoch=%lu finished=%lu\n",c,result.error,result.epoch,result.finished);
  char n[64];snprintf(n,sizeof n,"soundlabels_case%u_events.csv",c);buf_write(&csv,n);
  for(unsigned u=0;u<2;u++){snprintf(n,sizeof n,"soundlabels_case%u_cap%u.bin",c,u);hw_write(n,result.capture_pcm[u],sizeof result.capture_pcm[u]);}
 }
 buf_write(&info,"soundlabels_info.txt");
 consoleDemoInit();hw_done();
}
