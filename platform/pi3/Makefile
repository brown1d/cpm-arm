CIRCLEHOME = ../../deps/circle
OBJS = main.o console.o console_core.o console_echo.o
LIBS = $(CIRCLEHOME)/lib/usb/libusb.a $(CIRCLEHOME)/lib/input/libinput.a \
       $(CIRCLEHOME)/lib/fs/libfs.a $(CIRCLEHOME)/lib/libcircle.a
include $(CIRCLEHOME)/Rules.mk
-include $(DEPS)

vpath console_core.c ../../bios
vpath console_echo.c ../../apps
