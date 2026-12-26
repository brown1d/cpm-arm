CIRCLEHOME = ../../deps/circle
OBJS = main.o console.o console_core.o console_echo.o storage.o record_disk.o
INCLUDE += -I ../../build/disks
LIBS = $(CIRCLEHOME)/addon/fatfs/libfatfs.a $(CIRCLEHOME)/addon/SDCard/libsdcard.a \
       $(CIRCLEHOME)/lib/usb/libusb.a $(CIRCLEHOME)/lib/input/libinput.a \
       $(CIRCLEHOME)/lib/fs/libfs.a $(CIRCLEHOME)/lib/libcircle.a
include $(CIRCLEHOME)/Rules.mk
-include $(DEPS)

vpath console_core.c ../../bios
vpath record_disk.c ../../bios
vpath console_echo.c ../../apps
