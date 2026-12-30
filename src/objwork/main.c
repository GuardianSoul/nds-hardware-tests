// objwork: how much sprite (OBJ) work fits in a line, and what does a sprite cost?
// Two opaque 64 x 64 markers come last in the sprite list, behind up to 33 sprites on the same lines. The columns of a
// marker that are missing in the picture show where the DS ran out of time.
// The DS (DISPCNT bit 23 = 0): 2,124 units a line. A normal sprite costs its width, with 16 or 256 colors alike; a
// disabled entry between them costs 2; a rotated one 10 + 2 x its width.
// Cases k0 to k7: markers only; 32 wide sprites; 30 wide + 3 of width 32; 32 wide + one disabled entry; 32 wide at x 224;
// markers first, then 32 wide; 32 wide with 256 colors; 15 rotated ones (identity matrix).
// In case 4 the sprites cover the right half of the second marker: read only its columns 0 to 31 there.
// objwork_v1_kN.bin: the picture. _oam, _regs, _bg, _obj, _pal: the input as read back.
#include "../common/hwref.h"
#include <stdio.h>
#include <string.h>

#define LIMIT 3351398u
#define OBJ_BASE 0x06400000u
#define OBJ_PAL 0x05000200u
#define OAM_BASE 0x07000000u
static u16 image[256*192] __attribute__((aligned(32)));
static u16 bg_snapshot[32768] __attribute__((aligned(32)));
static u16 obj_snapshot[12288] __attribute__((aligned(32)));
static u16 palette_snapshot[512] __attribute__((aligned(32)));
static u16 oam[128][4], actual_oam[128][4];

static bool vblank(void)
{
    u32 t=now32();
    while(R_VCOUNT==192)if(now32()-t>LIMIT)return false;
    while(R_VCOUNT!=192)if(now32()-t>LIMIT)return false;
    return true;
}
static unsigned code(unsigned x,unsigned y)
{
    // Two adjacent rows identify all 64 columns using nonzero 4bpp texels.
    return 1+((y&1) ? x/15 : x%15);
}
static void tile_block(unsigned base,bool marker)
{
    // 2D OBJ mapping: row stride 32 tiles. Three 8x8-tile blocks at 0/8/16
    // occupy disjoint columns; no marker texel aliases ballast storage.
    for(unsigned y=0;y<64;y++)for(unsigned x=0;x<64;x+=4){
        u16 pixels=0;
        for(unsigned j=0;j<4;j++)pixels|=(marker ? code(x+j,y) : 1)<<(j*4);
        unsigned tile=base+(y/8)*32+x/8;
        REG16(OBJ_BASE+tile*32+(y&7)*4+(x&7)/2)=pixels;
    }
}
static void setup(void)
{
    R_VRAMCNT(0)=0x81;R_VRAMCNT(1)=0x82;R_VRAMCNT(2)=0x84;R_VRAMCNT(3)=0x80;
    // VRAM H/I are offsets 8/9; offset7 is WRAMCNT, not a VRAM bank.
    for(int i=4;i<7;i++)R_VRAMCNT(i)=0;
    R_VRAMCNT(8)=R_VRAMCNT(9)=0;
    REG32(0x04000000)=0x10080;
    REG32(0x04001000)=0x10080; // engine B forced blank: no extra 2D load
    for(unsigned i=0;i<32768;i++)REG16(0x06000000+i*2)=0;
    for(unsigned i=0;i<256;i++)REG16(0x05000000+i*2)=(i&31)|(((i>>3)&31)<<5)|(((i>>1)&31)<<10);
    for(unsigned i=0;i<8192;i++)REG16(0x06000000+i*2)=((i%255)+1)|(((i*7%255)+1)<<8);
    for(unsigned bg=0;bg<4;bg++){
        REG16(0x04000008+bg*2)=(1<<7)|((28+bg)<<8)|bg;
        REG16(0x04000010+bg*4)=bg*13;REG16(0x04000012+bg*4)=bg*7;
        for(unsigned i=0;i<1024;i++)REG16(0x06000000+(28+bg)*0x800+i*2)=(i+bg*23)&255;
    }
    REG16(0x04000050)=0x0241;REG16(0x04000052)=0x0808;
    REG16(0x0400004c)=0;REG16(0x0400006c)=0;
    for(unsigned i=0;i<256;i++)REG16(OBJ_PAL+i*2)=0;
    REG16(OBJ_PAL+2)=0x001f;
    for(unsigned i=1;i<16;i++){
        REG16(OBJ_PAL+(16+i)*2)=i|(31<<5);
        REG16(OBJ_PAL+(32+i)*2)=i|(31<<10);
    }
    for(unsigned i=0;i<12288;i++)REG16(OBJ_BASE+i*2)=0;
    tile_block(0,false);tile_block(8,true);tile_block(16,true);
    // Disjoint 8bpp2D block at tile index 512 (16 KiB), row stride 32 indices.
    // Each 8bpp tile takes two 32-byte indices. Solid index 1 shares the red of the sprites in front.
    for(unsigned y=0;y<64;y++)for(unsigned x=0;x<64;x+=2){
        unsigned tile=512+(y/8)*32+(x/8)*2;
        REG16(OBJ_BASE+tile*32+(y&7)*8+(x&7))=0x0101;
    }
    for(unsigned i=0;i<32768;i++)bg_snapshot[i]=REG16(0x06000000+i*2);
    for(unsigned i=0;i<12288;i++)obj_snapshot[i]=REG16(OBJ_BASE+i*2);
    for(unsigned i=0;i<256;i++){
        palette_snapshot[i]=REG16(0x05000000+i*2);
        palette_snapshot[256+i]=REG16(OBJ_PAL+i*2);
    }
    hw_write("objwork_v1_bg.bin",bg_snapshot,sizeof bg_snapshot);
    hw_write("objwork_v1_obj.bin",obj_snapshot,sizeof obj_snapshot);
    hw_write("objwork_v1_pal.bin",palette_snapshot,sizeof palette_snapshot);
}
static void configure(unsigned kind,unsigned count,unsigned width,unsigned first,unsigned m0,unsigned m1)
{
    memset(oam,0,sizeof oam);
    for(unsigned i=0;i<128;i++)oam[i][0]=0x0200; // disabled, non-affine
    for(unsigned i=0;i<count;i++){
        unsigned w=kind==2 ? (i<30 ? 64 : 32) : width;
        oam[first+i][0]=96|0x0400|(kind==6 ? 0x2000 : kind==7 ? 0x0100 : 0);
        oam[first+i][1]=((w==64 ? 3u : 2u)<<14)|(kind==4 ? 224u : 0u);
        oam[first+i][2]=kind==6 ? 512u : 0u;
    }
    oam[m0][0]=oam[m1][0]=96; // opaque markers, priority0
    oam[m0][1]=0xc000|128;oam[m1][1]=0xc000|192;
    oam[m0][2]=(1<<12)|8;oam[m1][2]=(2<<12)|16;
    if(kind==7){oam[0][3]=256;oam[1][3]=0;oam[2][3]=0;oam[3][3]=256;}
    for(unsigned i=0;i<128;i++)for(unsigned j=0;j<4;j++)REG16(OAM_BASE+i*8+j*2)=oam[i][j];
    // Bit 23 = 0, as in load2d.
    REG32(0x04000000)=0x11f00;
}
static void run(unsigned kind)
{
    // 0 markers only; 1 wide; 2 mixed widths; 3 disabled gap;
    // 4 right clipped; 5 markers first; 6 normal 8bpp; 7 identity affine.
    unsigned count=kind==0 ? 0 : kind==2 ? 33 : kind==7 ? 15 : 32;
    unsigned width=kind==2 ? 0 : 64; // mixed width is spelled out by actual OAM
    unsigned first=kind==5 ? 2 : 0;
    unsigned m0=kind==5 ? 0 : kind==7 ? 15 : (kind==2||kind==3) ? 33 : 32;
    unsigned m1=m0+1;
    char key[48];snprintf(key,sizeof key,"k%u",kind);
    if(!hw_step_begin("objwork_v1_progress.txt",key))return;
    bool timeout=!vblank();
    configure(kind,count,width,first,m0,m1);
    if(!vblank())timeout=true; // settle a whole visible frame before capture
    u32 dispcnt=REG32(0x04000000),start=R_VCOUNT,t=now32();
    if(!timeout){
        R_DISPCAP=DCAP_ENABLE|DCAP_MODE(DCAP_MODE_A)|DCAP_SRC_A(DCAP_SRC_A_COMPOSITED)|
            DCAP_SIZE(DCAP_SIZE_256x192)|DCAP_BANK(3);
        while(R_DISPCAP&DCAP_ENABLE)if(now32()-t>LIMIT){timeout=true;break;}
    }
    u32 ticks=now32()-t,end=R_VCOUNT,cap=R_DISPCAP;
    R_DISPCAP=0;
    for(unsigned i=0;i<256*192;i++)image[i]=REG16(0x06860000+i*2);
    for(unsigned i=0;i<128;i++)for(unsigned j=0;j<4;j++)actual_oam[i][j]=REG16(OAM_BASE+i*8+j*2);
    bool same=!memcmp(oam,actual_oam,sizeof oam),saved=true;
    char name[80];snprintf(name,sizeof name,"objwork_v1_k%u.bin",kind);
    saved=hw_write(name,image,sizeof image)&&saved;
    snprintf(name,sizeof name,"objwork_v1_k%u_oam.bin",kind);
    saved=hw_write(name,actual_oam,sizeof actual_oam)&&saved;
    Buf regs={0};buf_printf(&regs,"field,value_hex\ndispcnt,%08lx\n",(unsigned long)dispcnt);
    for(unsigned i=0;i<4;i++){
        buf_printf(&regs,"bg%u_cnt,%04x\nbg%u_hofs,%04x\nbg%u_vofs,%04x\n",i,
            REG16(0x04000008+i*2),i,REG16(0x04000010+i*4),i,REG16(0x04000012+i*4));
    }
    for(unsigned i=0;i<9;i++)buf_printf(&regs,"vramcnt%u,%02x\n",i,R_VRAMCNT(i<7 ? i : i+1));
    buf_printf(&regs,"wramcnt,%02x\n",REG8(0x04000247));
    buf_printf(&regs,"dispcnt_b,%08lx\npowcnt1,%04x\n",(unsigned long)REG32(0x04001000),R_POWCNT1);
    buf_printf(&regs,"bldcnt,%04x\nbldalpha,%04x\nmosaic,%04x\nmaster_bright,%04x\n",
        REG16(0x04000050),REG16(0x04000052),REG16(0x0400004c),REG16(0x0400006c));
    snprintf(name,sizeof name,"objwork_v1_k%u_regs.csv",kind);saved=buf_write(&regs,name)&&saved;
    Buf row={0};buf_printf(&row,"%u,%u,%u,%u,%u,%u,%u,%lu,%lu,%lu,%u,%08lx,%u\n",
        kind,count,width,first,count+2,m0,m1,(unsigned long)start,(unsigned long)end,
        (unsigned long)ticks,timeout,(unsigned long)cap,same);
    saved=buf_append(&row,"objwork_v1.csv")&&saved;
    if(saved&&!timeout)hw_step_done("objwork_v1_progress.txt",key);
}
int main(void)
{
    hw_init("objwork v1 - sprite work per line");
    hw_csv_header("objwork_v1.csv","kind,count,ballast_width,ballast_first,eligible,marker0_index,marker1_index,start_line,end_line,capture_ticks,timeout,capture_control_after,oam_readback_match\n");
    setup();
    for(unsigned kind=0;kind<8;kind++)run(kind);
    consoleDemoInit();
    Buf info={0};buf_printf(&info,"objwork v1; built " __DATE__ " " __TIME__ "\n");
    buf_write(&info,"objwork_v1_info.txt");hw_done();
}
