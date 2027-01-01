# Nintendo DS hardware tests. Needs devkitARM with libnds 2 (calico) and libfat.
#   make -C src            -> roms/<program>.nds, every program
#   make -C src cputime    -> one program
DEVKITPRO ?= /opt/devkitpro
DEVKITARM ?= $(DEVKITPRO)/devkitARM
CALICO := $(DEVKITPRO)/calico
LIBNDS := $(DEVKITPRO)/libnds
CC := $(DEVKITARM)/bin/arm-none-eabi-gcc
NDSTOOL ?= $(DEVKITPRO)/tools/bin/ndstool
OUT ?= ../build
ROMS ?= ../roms
ARCH := -march=armv5te -mtune=arm946e-s
CFLAGS := -O2 -Wall -Wno-missing-braces $(ARCH) -mthumb -D__NDS__ -DARM9 -I$(CALICO)/include -I$(LIBNDS)/include -ffunction-sections -fdata-sections
CFLAGS7 := -O2 -Wall -mcpu=arm7tdmi -mthumb -D__NDS__ -DARM7 -I$(CALICO)/include -ffunction-sections -fdata-sections
LDFLAGS := -specs=$(CALICO)/share/ds9.specs $(ARCH) -L$(CALICO)/lib -L$(LIBNDS)/lib
LIBS := -lfat -lnds9 -lcalico_ds9 -lm
ICON := $(CALICO)/share/nds-icon.bmp

# programs with the stock ARM7 side, and programs with an ARM7 side of their own
STD := gxtime gxlatency gxtest gxread rdtimeline scaledoff cap3d rules3d memtime sndcap rand3d gxcount dmacpu cputime lat2d load3d load2d vramcnt sndq late3d tmcnt wbuf cacheorg openq dmaslip busload stress3d gxwords hdirty capsrc clipfac lim3d objwork swapline arm9ldm iophase mathprobe
# (WRAM7: their ARM7 side lies in private WRAM only)
WRAM7 := arm7fetch arm7thumb a7mulphase a7mulmix timerphase soundlabels
OWN := arm7time perftime dsunits wramarb rtcprobe $(WRAM7)

gxtime_SRC := gxtime/main.c gxtime/run.itcm.c
gxtime_TITLE := hwref GX timing
gxlatency_SRC := gxlatency/main.c gxlatency/read.itcm.c gxtime/run.itcm.c
gxlatency_TITLE := hwref new GX timing
gxtest_SRC := gxtest/main.c gxtime/run.itcm.c
gxtest_TITLE := hwref GX test costs
gxread_SRC := gxread/main.c gxread/read.itcm.c gxread/gxwait.itcm.c
gxread_TITLE := hwref GX result reads
rdtimeline_SRC := rdtimeline/main.c common/gxplay.c
rdtimeline_TITLE := hwref render progress
scaledoff_SRC := scaledoff/main.c
scaledoff_TITLE := hwref scaled offsets
cap3d_SRC := cap3d/main.c
cap3d_TITLE := hwref 3D capture
rules3d_SRC := rules3d/main.c
rules3d_TITLE := hwref 3D rules
memtime_SRC := $(wildcard memtime/*.c)
memtime_TITLE := hwref memory timing
sndcap_SRC := $(wildcard sndcap/*.c)
sndcap_TITLE := hwref sound capture
rand3d_SRC := rand3d/main.c rand3d/gen.c common/gxplay.c
rand3d_TITLE := hwref random 3D scenes
gxcount_SRC := gxcount/main.c common/gxplay.c
gxcount_TITLE := hwref polygon/vertex counts
dmacpu_SRC := dmacpu/main.c dmacpu/run.itcm.c
dmacpu_TITLE := hwref CPU during DMA
cputime_SRC := cputime/main.c
cputime_TITLE := hwref ARM9 cycles per op
lat2d_SRC := lat2d/main.c common/gxplay.c
lat2d_TITLE := hwref 2D latch timing
load3d_SRC := load3d/main.c common/gxplay.c
load3d_TITLE := hwref 3D render load
load2d_SRC := load2d/main.c
load2d_TITLE := hwref 2D load
vramcnt_SRC := vramcnt/main.c vramcnt/run.itcm.c
vramcnt_TITLE := hwref VRAMCNT remap timing
sndq_SRC := sndq/main.c
sndq_TITLE := hwref sound questions
late3d_SRC := late3d/main.c common/gxplay.c
late3d_TITLE := hwref late 3D lines
tmcnt_SRC := tmcnt/main.c
tmcnt_TITLE := hwref TMCNT_H read-back
wbuf_SRC := wbuf/main.c
wbuf_TITLE := hwref ARM9 write buffer
cacheorg_SRC := cacheorg/main.c cacheorg/run.itcm.c
cacheorg_TITLE := hwref ARM9 cache organisation
openq_SRC := openq/main.c openq/run.itcm.c
openq_TITLE := hwref open questions
dmaslip_SRC := dmaslip/main.c dmaslip/run.itcm.c
dmaslip_TITLE := hwref ARM9 access during DMA
busload_SRC := busload/main.c common/gxplay.c
busload_TITLE := hwref bus contention
stress3d_SRC := stress3d/main.c common/gxplay.c
stress3d_TITLE := hwref 3D worst cases
gxwords_SRC := gxwords/main.c gxwords/run.itcm.c
gxwords_TITLE := hwref GX words
hdirty_SRC := hdirty/main.c
hdirty_TITLE := hwref dcache
capsrc_SRC := capsrc/main.c
capsrc_TITLE := hwref capture source
clipfac_SRC := clipfac/main.c
clipfac_TITLE := hwref clipping
lim3d_SRC := lim3d/main.c common/gxplay.c
lim3d_TITLE := hwref 3D limits
objwork_SRC := objwork/main.c
objwork_TITLE := hwref sprite work
swapline_SRC := swapline/main.c
swapline_TITLE := hwref screen swap
arm9ldm_SRC := arm9ldm/main.c memtime/run.itcm.c memtime/sled.c
arm9ldm_TITLE := hwref ARM9 load multiple
arm9ldm_EXTRA := $(OUT)/9/arm9ldm/kernels.o
iophase_SRC := iophase/main.c
iophase_TITLE := hwref ARM9 I/O accesses
mathprobe_SRC := mathprobe/main.c
mathprobe_TITLE := hwref square root
cap3d_EXTRA := $(OUT)/font.o
rules3d_EXTRA := $(OUT)/font.o
arm7time_SRC := arm7time/main.c
perftime_SRC := perftime/main.c
wramarb_SRC := wramarb/main.c
dsunits_SRC := $(patsubst %,dsunits/%.c,main bus disp gx snd latch objw a7 cmo new new2 a7load swp gxbusy run.itcm cmo.itcm a7load.itcm) common/gxplay.c
rtcprobe_SRC := rtcprobe/main.c
$(foreach p,$(WRAM7),$(eval $(p)_SRC := $(p)/main.c common/quiet.itcm.c))
arm7fetch_OBJ7 := arm7 kernels kernels-asm
arm7thumb_OBJ7 := arm7 kernels timer
a7mulphase_OBJ7 := arm7 kernel
a7mulmix_OBJ7 := arm7 kernel
timerphase_OBJ7 := arm7 timer
soundlabels_OBJ7 := arm7 measure
arm7time_TITLE := hwref ARM7 timing
perftime_TITLE := hwref peripheral timing
dsunits_TITLE := hwref unit questions
wramarb_TITLE := hwref WRAM arbitration
rtcprobe_TITLE := hwref clock chip
arm7fetch_TITLE := hwref ARM7 code fetch
arm7thumb_TITLE := hwref ARM7 Thumb and timers
a7mulphase_TITLE := hwref ARM7 multiply
a7mulmix_TITLE := hwref ARM7 mixed multiplies
timerphase_TITLE := hwref ARM7 timer phase
soundlabels_TITLE := hwref capture of a channel

# (src/bare: no libnds, no files; the result is on the screen)
BARE := cleardef ipcrace wake3d

.PHONY: all $(STD) $(OWN) $(BARE) dstrip dstrip2 dstrip3
.SECONDARY:
all: $(STD) $(OWN) $(BARE) dstrip dstrip2 dstrip3
$(STD) $(OWN) $(BARE) dstrip dstrip2 dstrip3: %: $(ROMS)/%.nds

$(OUT)/9/%.itcm.o: %.itcm.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -marm -mlong-calls -MMD -c $< -o $@
$(OUT)/9/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -MMD -c $< -o $@
$(OUT)/7/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS7) -MMD -c $< -o $@
$(OUT)/9/%.o: %.S
	@mkdir -p $(@D)
	$(CC) $(ARCH) -c $< -o $@
$(OUT)/7/%.o: %.S
	@mkdir -p $(@D)
	$(CC) -mcpu=arm7tdmi -c $< -o $@
$(OUT)/7/soundlabels/%.o: CFLAGS7 += -marm
$(OUT)/font.c: font/mkfont.py
	@mkdir -p $(@D)
	python3 $< $@
$(OUT)/font.o: $(OUT)/font.c
	$(CC) $(CFLAGS) -c $< -o $@

define elf9
$(OUT)/$(1).elf: $$(patsubst %.c,$(OUT)/9/%.o,$$($(1)_SRC) common/hwref.c) $$($(1)_EXTRA)
	$(CC) $(LDFLAGS) $$^ $(LIBS) -o $$@
endef
$(foreach p,$(STD) $(OWN),$(eval $(call elf9,$(p))))

$(OUT)/wramarb-ds7.ld: $(CALICO)/lib/ds7.ld wramarb/linker.py
	python3 wramarb/linker.py $< $@
$(OUT)/wramarb7.elf: $(OUT)/7/wramarb/arm7.o $(OUT)/wramarb-ds7.ld
	$(CC) -specs=$(CALICO)/share/ds7.specs -mcpu=arm7tdmi -L$(CALICO)/lib -Wl,-T,$(OUT)/wramarb-ds7.ld $< -lcalico_ds7 -o $@
$(OUT)/wram7-ds7.ld: $(CALICO)/lib/ds7.ld wramarb/linker.py
	@mkdir -p $(@D)
	python3 wramarb/linker.py $< $@
	echo '__sl_code_end = ADDR(.wram) + SIZEOF(.wram);' >> $@
define elf7w
$(OUT)/$(1)7.elf: $$(patsubst %,$(OUT)/7/$(1)/%.o,$$($(1)_OBJ7)) $(OUT)/wram7-ds7.ld
	$(CC) -specs=$(CALICO)/share/ds7.specs -mcpu=arm7tdmi -L$(CALICO)/lib -Wl,-T,$(OUT)/wram7-ds7.ld $$(filter %.o,$$^) -lcalico_ds7 -o $$@
endef
$(foreach p,$(WRAM7),$(eval $(call elf7w,$(p))))
$(OUT)/%7.elf: $(OUT)/7/%/arm7.o
	$(CC) -specs=$(CALICO)/share/ds7.specs -mcpu=arm7tdmi -L$(CALICO)/lib $< -lcalico_ds7 -o $@

$(STD:%=$(ROMS)/%.nds): $(ROMS)/%.nds: $(OUT)/%.elf
	@mkdir -p $(@D)
	$(NDSTOOL) -c $@ -9 $< -7 $(CALICO)/bin/ds7_maine.elf -b $(ICON) "$($*_TITLE);hardware reference;results in /hwref/" >/dev/null
$(OWN:%=$(ROMS)/%.nds): $(ROMS)/%.nds: $(OUT)/%.elf $(OUT)/%7.elf
	@mkdir -p $(@D)
	$(NDSTOOL) -c $@ -9 $< -7 $(OUT)/$*7.elf -b $(ICON) "$($*_TITLE);hardware reference;results in /hwref/" >/dev/null

# dstrip: ipcsnd, busorder, 17 steps of dsunits and its own parts in one ROM, with one ARM7 program; results in /hwref/dstrip.
# Each of the three is linked by itself first, with only its main visible. The id stands in every result file: change it with the source,
# or a card with an older run on it says DONE at once.
TRIP_ID := 846f0e19bcdc
TRIP_DEFS := '-DHWREF_DIR="fat:/hwref/dstrip"' -DDSTRIP -DDSUNITS_NEW -DNO_A7LOAD '-DBUILD_ID="$(TRIP_ID)"'
ipcsnd_TSRC := ipcsnd/main.c
busorder_TSRC := busorder/main.c busorder/run.itcm.c
dsunits_TSRC := $(patsubst %,dsunits/%.c,main bus disp gx snd latch objw a7 cmo new new2 swp gxbusy run.itcm cmo.itcm) common/gxplay.c
define tripchain
$(OUT)/trip/$(1).o: $$(patsubst %.c,$(OUT)/trip/$(1)/%.o,$$($(1)_TSRC))
	$(DEVKITARM)/bin/arm-none-eabi-ld -r $$^ -o $$@.tmp
	$(DEVKITARM)/bin/arm-none-eabi-objcopy --keep-global-symbol=hwref_main_$(1) $$@.tmp $$@
$(OUT)/trip/$(1)/%.itcm.o: %.itcm.c
	@mkdir -p $$(@D)
	$(CC) $(CFLAGS) $(TRIP_DEFS) -marm -mlong-calls -MMD -c $$< -o $$@.tmp
	$(DEVKITARM)/bin/arm-none-eabi-objcopy --prefix-alloc-sections=.itcm $$@.tmp $$@
$(OUT)/trip/$(1)/%.o: %.c
	@mkdir -p $$(@D)
	$(CC) $(CFLAGS) $(TRIP_DEFS) -Dmain=hwref_main_$(1) -MMD -c $$< -o $$@
endef
$(foreach p,ipcsnd busorder dsunits,$(eval $(call tripchain,$(p))))
$(OUT)/trip/own/%.itcm.o: %.itcm.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(TRIP_DEFS) -marm -mlong-calls -MMD -c $< -o $@
$(OUT)/trip/own/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(TRIP_DEFS) -MMD -c $< -o $@
$(OUT)/trip7/arm7_bo.o: CFLAGS7 += -marm
$(OUT)/trip7/%.o: dstrip/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS7) -MMD -c $< -o $@
$(OUT)/dstrip7.elf: $(patsubst %,$(OUT)/trip7/%.o,arm7 arm7_bo arm7_is arm7_ds)
	$(CC) -specs=$(CALICO)/share/ds7.specs -mcpu=arm7tdmi -L$(CALICO)/lib $^ -lcalico_ds7 -o $@
$(OUT)/dstrip.elf: $(patsubst %,$(OUT)/trip/own/dstrip/%.o,main gx zedge code ime sleep run.itcm) $(OUT)/trip/own/common/hwref.o $(OUT)/trip/own/common/gxplay.o \
  $(patsubst %,$(OUT)/trip/%.o,ipcsnd busorder dsunits)
	$(CC) $(LDFLAGS) $^ $(LIBS) -o $@
$(ROMS)/dstrip.nds: $(OUT)/dstrip.elf $(OUT)/dstrip7.elf
	@mkdir -p $(@D)
	$(NDSTOOL) -c $@ -9 $< -7 $(OUT)/dstrip7.elf -b $(ICON) "hwref all in one trip;hardware reference;results in /hwref/dstrip/" >/dev/null

# dstrip2: results in /hwref/dstrip2, its ARM7 program in private WRAM. The id: as for dstrip.
D2_DEFS := '-DHWREF_DIR="fat:/hwref/dstrip2"' '-DBUILD_ID="80b3f15607cf"'
$(OUT)/d2/%.itcm.o: %.itcm.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(D2_DEFS) -marm -mlong-calls -MMD -c $< -o $@
$(OUT)/d2/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(D2_DEFS) -MMD -c $< -o $@
$(OUT)/dstrip27.elf: $(OUT)/7/dstrip2/arm7.o $(OUT)/wramarb-ds7.ld
	$(CC) -specs=$(CALICO)/share/ds7.specs -mcpu=arm7tdmi -L$(CALICO)/lib -Wl,-T,$(OUT)/wramarb-ds7.ld $< -lcalico_ds7 -o $@
$(OUT)/dstrip2.elf: $(patsubst %,$(OUT)/d2/%.o,$(patsubst %,dstrip2/%,main dma pics panels z23 run.itcm) common/hwref common/gxplay)
	$(CC) $(LDFLAGS) $^ $(LIBS) -o $@
$(ROMS)/dstrip2.nds: $(OUT)/dstrip2.elf $(OUT)/dstrip27.elf
	@mkdir -p $(@D)
	$(NDSTOOL) -c $@ -9 $< -7 $(OUT)/dstrip27.elf -b $(ICON) "hwref DMA and 3D rules;hardware reference;results in /hwref/dstrip2/" >/dev/null

# dstrip3: results in /hwref/dstrip3, its ARM7 program in private WRAM. The id: as for dstrip.
D3_DEFS := '-DHWREF_DIR="fat:/hwref/dstrip3"' '-DBUILD_ID="e7e539fd93ef"'
$(OUT)/d3/%.itcm.o: %.itcm.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(D3_DEFS) -marm -mlong-calls -MMD -c $< -o $@
$(OUT)/d3/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(D3_DEFS) -MMD -c $< -o $@
$(OUT)/dstrip37.elf: $(OUT)/7/dstrip3/arm7.o $(OUT)/wramarb-ds7.ld
	$(CC) -specs=$(CALICO)/share/ds7.specs -mcpu=arm7tdmi -L$(CALICO)/lib -Wl,-T,$(OUT)/wramarb-ds7.ld $< -lcalico_ds7 -o $@
$(OUT)/dstrip3.elf: $(patsubst %,$(OUT)/d3/%.o,$(patsubst %,dstrip3/%,main oam cnt mrd void run.itcm mrd.itcm) common/hwref common/gxplay)
	$(CC) $(LDFLAGS) $^ $(LIBS) -o $@
$(ROMS)/dstrip3.nds: $(OUT)/dstrip3.elf $(OUT)/dstrip37.elf
	@mkdir -p $(@D)
	$(NDSTOOL) -c $@ -9 $< -7 $(OUT)/dstrip37.elf -b $(ICON) "hwref OAM, DMA, empty space;hardware reference;results in /hwref/dstrip3/" >/dev/null

# src/bare: both CPUs from a start file of their own, the ARM7 program in shared WRAM
BCF := -O2 -marm -ffreestanding -fno-builtin -fno-pic -mfloat-abi=soft -Wall -Wno-unused-parameter
BCF9 := $(BCF) -mcpu=arm946e-s -DA7BASE=0x037F8000
BCF7 := $(BCF) -mcpu=arm7tdmi -DA7BASE=0x037F8000
BH := $(wildcard bare/common/*.h bare/*/*.h)
cleardef_CODE := TSCD
cleardef_NAME := Clear depth
ipcrace_CODE := TIPR
ipcrace_NAME := IPC FIFO interrupts
wake3d_CODE := TWKD
wake3d_NAME := 3D after a sleep
$(OUT)/bare/font.c: bare/mkfont.py
	@mkdir -p $(@D)
	python3 $< $@
$(OUT)/bare/crt9.o: bare/common/crt0.s
	@mkdir -p $(@D)
	$(CC) -mcpu=arm946e-s -Wa,-defsym,ARM9=1 -c $< -o $@
$(OUT)/bare/crt7.o: bare/common/crt0.s
	@mkdir -p $(@D)
	$(CC) -mcpu=arm7tdmi -c $< -o $@
$(OUT)/bare/%9.o: bare/%/arm9.c $(BH)
	@mkdir -p $(@D)
	$(CC) $(BCF9) -c $< -o $@
$(OUT)/bare/%7.o: bare/%/arm7.c $(BH)
	@mkdir -p $(@D)
	$(CC) $(BCF7) -c $< -o $@
$(OUT)/bare/con.o $(OUT)/bare/results.o: $(OUT)/bare/%.o: bare/common/%.c $(BH)
	@mkdir -p $(@D)
	$(CC) $(BCF9) -c $< -o $@
$(OUT)/bare/font.o: $(OUT)/bare/font.c
	$(CC) $(BCF9) -c $< -o $@
$(OUT)/bare/%9.elf: $(OUT)/bare/crt9.o $(OUT)/bare/%9.o $(OUT)/bare/con.o $(OUT)/bare/results.o $(OUT)/bare/font.o bare/common/ds.ld
	$(CC) -mcpu=arm946e-s -nostdlib -T bare/common/ds.ld -Wl,--defsym=__base=0x02000000 $(filter %.o,$^) -lgcc -o $@
$(OUT)/bare/%7.elf: $(OUT)/bare/crt7.o $(OUT)/bare/%7.o bare/common/ds.ld
	$(CC) -mcpu=arm7tdmi -nostdlib -T bare/common/ds.ld -Wl,--defsym=__base=0x037F8000 $(filter %.o,$^) -lgcc -o $@
$(OUT)/bare/%.bin: $(OUT)/bare/%.elf
	$(DEVKITARM)/bin/arm-none-eabi-objcopy -O binary $< $@
$(patsubst %,$(ROMS)/%.nds,$(BARE)): $(ROMS)/%.nds: $(OUT)/bare/%9.bin $(OUT)/bare/%7.bin bare/mknds.py
	@mkdir -p $(@D)
	python3 bare/mknds.py $@ --title $* --name "$($*_NAME)" --code $($*_CODE) --arm9 $< --arm7 $(word 2,$^) --arm7-ram 0x037F8000 >/dev/null

-include $(shell find $(OUT) -name "*.d" 2>/dev/null)
