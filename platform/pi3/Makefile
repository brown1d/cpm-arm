CIRCLEHOME = ../../deps/circle
M3 = ../../deps/cpm-m3/CPM-M3/target/os
M3_UNITS = bdosmain bdosmisc bdosrw ccp conbdos dskutil fileio iosys calledbydri
OBJS = main.o console.o console_core.o console_echo.o terminal.o terminal_config.o terminal_display.o storage.o network.o monitor.o monitor_entry.o clock.o record_disk.o m3_bios.o session.o \
       native.o z80_guest.o z80emu.o arm_image.o arm_debug.o debug_entry.o native_entry.o \
       $(addprefix m3_,$(addsuffix .o,$(M3_UNITS)))
INCLUDE += -I ../../build/disks
INCLUDE += -I $(M3)/h
LDFLAGS += -T tpa.ld
LIBS = $(CIRCLEHOME)/lib/net/libnet.a $(CIRCLEHOME)/lib/sched/libsched.a \
       $(CIRCLEHOME)/addon/fatfs/libfatfs.a $(CIRCLEHOME)/addon/SDCard/libsdcard.a \
       $(CIRCLEHOME)/lib/usb/libusb.a $(CIRCLEHOME)/lib/input/libinput.a \
       $(CIRCLEHOME)/lib/fs/libfs.a $(CIRCLEHOME)/lib/libcircle.a
include $(CIRCLEHOME)/Rules.mk
-include $(DEPS)

$(TARGET).img: tpa.ld
vpath console_core.c ../../bios
vpath record_disk.c ../../bios
vpath terminal.c ../../bios
vpath terminal_config.c ../../bios
vpath m3_bios.c ../../bios
vpath console_echo.c ../../apps
vpath clock.c ../../cpm
vpath session.c ../../cpm
vpath native.c ../../cpm
vpath z80_guest.c ../../cpm
vpath z80emu.c ../../cpm/z80core
vpath arm_image.c ../../cpm
vpath arm_debug.c ../../cpm
vpath %.c ../../build/cpm-m3 $(M3)/dri-68k $(M3)/glue

# The original CCP has a private strcmp with different semantics from Circle's.
M3_CFLAGS = $(ARCH) -std=gnu89 -ffreestanding -fno-strict-aliasing -fno-common \
            -ffunction-sections -fdata-sections -O1 -g -Wno-pointer-compare \
            -I ../../cpm -I $(M3)/dri-68k -I $(M3)/h

m3_ccp.o m3_ccp.d: M3_DEFINES = -Dstrcmp=m3_ccp_strcmp
m3_calledbydri.o m3_calledbydri.d: M3_DEFINES = -Dbdos=m3_bdos
m3_bdosmisc.o m3_bdosmisc.d: M3_DEFINES = -Dbios_wboot=m3_warm_start

m3_%.o: %.c
	@echo "  M3    $@"
	@$(CC) $(M3_CFLAGS) $(M3_DEFINES) -c -o $@ $<

m3_%.d: %.c
	@$(CC) $(M3_CFLAGS) $(M3_DEFINES) -M -MG -MT m3_$*.o -MT $@ -MF $@ $<
