PY = python3
# Use the Pi 3 system timer on hardware and under QEMU.
# Circle consumes the kernel reservation in both startup.S and its C++ memory
# code. The linker independently limits the actual image to below the TPA.
TARGET_FLAGS = RASPPI=3 AARCH=32 OPTIMIZE="-O2 -DKERNEL_MAX_SIZE=0x01400000" \
               EXTRAINCLUDE="-DNO_PHYSICAL_COUNTER -DNO_SDHOST -DDEFAULT_KEYMAP='\"US\"' -I$(CURDIR)/platform/pi3/libc"
CIRCLE_LIB_DIRS = deps/circle/lib deps/circle/lib/usb deps/circle/lib/input deps/circle/lib/fs \
                  deps/circle/addon/SDCard deps/circle/addon/fatfs

ifeq ($(shell uname -s),Darwin)
AARCH64_AS ?= xcrun clang --target=aarch64-linux-gnu -c
AARCH64_OBJCOPY ?= $(shell brew --prefix binutils)/bin/gobjcopy
else
AARCH64_AS ?= aarch64-linux-gnu-as
AARCH64_OBJCOPY ?= aarch64-linux-gnu-objcopy
endif

.PHONY: all doctor audit kernel m3-input bootdir check disks check-disks apps dr-apps dr-disk phase09-apps test qemu qemu-boot qemu-console qemu-interactive qemu-dr-interactive qemu-storage qemu-ccp qemu-native qemu-utilities qemu-dr-utilities qemu-phase09-utilities release release-source verify qemu-release clean
all: test qemu
doctor:
	$(PY) tools/project.py doctor "$(AARCH64_AS)" "$(AARCH64_OBJCOPY)"
audit:
	$(PY) tools/project.py $@
build/disks/disk_geometry.h: tools/disks.py
	$(PY) tools/disks.py geometry
kernel: build/disks/disk_geometry.h m3-input
	$(PY) tools/project.py prepare
	@set -e; for dir in $(CIRCLE_LIB_DIRS); do $(MAKE) -C "$$dir" $(TARGET_FLAGS); done
	$(MAKE) -C platform/pi3 $(TARGET_FLAGS)
	$(PY) tools/project.py inspect
bootdir: kernel
	$(PY) tools/project.py stage
check:
	$(PY) tools/project.py check
disks: build/disks/disk_geometry.h
	$(PY) tools/disks.py generate
check-disks: disks
	PATH="$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/disks.py verify
DR_APPS = ED.ARM PIP.ARM STAT.ARM DUMP.ARM COPY.ARM DDT.ARM
apps: $(addprefix build/apps/,$(DR_APPS)) build/apps/HELLO.ARM build/apps/THUMB.ARM build/apps/BIOSTEST.ARM build/apps/SYNC.ARM
DR_SRC = deps/cpm-m3/CPM-M3/target/apps/dri-8k
DR_FLAGS = -mcpu=cortex-a53 -marm -mfloat-abi=soft -std=gnu89 -ffreestanding -fno-strict-aliasing -fwrapv -fsigned-char -fpack-struct -I$(DR_SRC)
dr-apps: $(addprefix build/dr-apps/,$(DR_APPS))
$(addprefix build/apps/,$(DR_APPS)): build/apps/%: build/dr-apps/% Makefile
	mkdir -p build/apps
	cp $< $@
dr-disk: apps
	$(PY) tools/disks.py dr
phase09-apps: build/apps/phase09/ED.ARM build/apps/phase09/PIP.ARM build/apps/SYNC.ARM
m3-input:
	$(PY) tools/project.py verify-m3
build/dr-apps/input: vendor/cpm-m3.tgz | m3-input
	mkdir -p build/dr-apps
	touch $@
build/dr-apps/ed.o: build/dr-apps/input apps/arm/dr_runtime.h | m3-input
	arm-none-eabi-gcc $(DR_FLAGS) -O0 -include apps/arm/dr_runtime.h -Dsetjmp=dr_setjmp -Dlongjmp=dr_longjmp -c $(DR_SRC)/ed.c -o $@
build/dr-apps/stat.o build/dr-apps/qsort.o: build/dr-apps/%.o: build/dr-apps/input | m3-input
	arm-none-eabi-gcc $(DR_FLAGS) -O0 -c $(DR_SRC)/$*.c -o $@
build/dr-apps/pip.c: apps/arm/dr-pip.patch build/dr-apps/input | m3-input
	$(PY) tools/project.py prepare-dr-pip
build/dr-apps/pip.o: build/dr-apps/pip.c apps/arm/dr_runtime.h | m3-input
	arm-none-eabi-gcc $(DR_FLAGS) -O0 -include apps/arm/dr_runtime.h -Dsetjmp=dr_setjmp -Dlongjmp=dr_longjmp -c $< -o $@
build/dr-apps/runtime.o: apps/arm/dr_runtime.c cpm/arm_abi.h build/dr-apps/input
	arm-none-eabi-gcc $(DR_FLAGS) -O2 -Wall -Wextra -Werror -c $< -o $@
build/dr-apps/context.o: apps/arm/dr_context.S
	mkdir -p build/dr-apps
	arm-none-eabi-gcc -mcpu=cortex-a53 -marm -c $< -o $@
build/dr-apps/ED.ARM: build/dr-apps/ed.o
build/dr-apps/PIP.ARM: build/dr-apps/pip.o
build/dr-apps/STAT.ARM: build/dr-apps/stat.o build/dr-apps/qsort.o
build/dr-apps/ED.ARM build/dr-apps/PIP.ARM build/dr-apps/STAT.ARM: build/apps/start.o build/dr-apps/context.o build/dr-apps/runtime.o apps/arm/image.ld
	arm-none-eabi-ld --no-warn-rwx-segments -T apps/arm/image.ld $(filter %.o,$^) -o $@.elf
	arm-none-eabi-objcopy -O binary -j .image $@.elf $@
build/dr-apps/copy.o: build/disks/disk_geometry.h
build/dr-apps/dump.o build/dr-apps/copy.o build/dr-apps/ddt.o: build/dr-apps/%.o: apps/arm/%.c apps/arm/utility.h cpm/arm_abi.h
	mkdir -p build/dr-apps
	arm-none-eabi-gcc -mcpu=cortex-a53 -marm -Os -std=c11 -Wall -Wextra -Werror -ffreestanding -ffunction-sections -fdata-sections -Ibuild/disks -c $(filter %.c,$^) -o $@
build/dr-apps/DUMP.ARM: build/dr-apps/dump.o
build/dr-apps/COPY.ARM: build/dr-apps/copy.o
build/dr-apps/DDT.ARM: build/dr-apps/ddt.o
build/dr-apps/DUMP.ARM build/dr-apps/COPY.ARM build/dr-apps/DDT.ARM: build/apps/start.o build/apps/utility.o apps/arm/image.ld
	arm-none-eabi-ld --no-warn-rwx-segments --gc-sections -T apps/arm/image.ld $(filter %.o,$^) -o $@.elf
	arm-none-eabi-objcopy -O binary -j .image $@.elf $@
build/apps/hello.o build/apps/thumb.o: apps/arm/hello.S
build/apps/biostest.o: apps/arm/biostest.S
build/apps/native_abi.o: tests/native_abi.S
build/apps/hello.o build/apps/thumb.o build/apps/biostest.o build/apps/native_abi.o: apps/arm/header.inc cpm/arm_abi.h
	mkdir -p build/apps
	arm-none-eabi-gcc -mcpu=cortex-a53 $(if $(filter %/thumb.o,$@),-DCPM_APP_THUMB) -c $(filter %.S,$^) -o $@
build/apps/%.elf: build/apps/%.o apps/arm/image.ld
	arm-none-eabi-ld --no-warn-rwx-segments -T apps/arm/image.ld $< -o $@
build/apps/start.o: apps/arm/start.S apps/arm/header.inc cpm/arm_abi.h
	mkdir -p build/apps
	arm-none-eabi-gcc -mcpu=cortex-a53 -c $< -o $@
build/apps/ed.o build/apps/pip.o build/apps/sync.o build/apps/utility.o: build/apps/%.o: apps/arm/%.c apps/arm/utility.h cpm/arm_abi.h
	mkdir -p build/apps
	arm-none-eabi-gcc -mcpu=cortex-a53 -marm -Os -std=c11 -Wall -Wextra -Werror -ffreestanding -ffunction-sections -fdata-sections -c $< -o $@
build/apps/ed.elf build/apps/pip.elf build/apps/sync.elf: build/apps/%.elf: build/apps/%.o build/apps/start.o build/apps/utility.o apps/arm/image.ld
	arm-none-eabi-ld --no-warn-rwx-segments --gc-sections -T apps/arm/image.ld $(filter %.o,$^) -o $@
build/apps/HELLO.ARM: build/apps/hello.elf
build/apps/THUMB.ARM: build/apps/thumb.elf
build/apps/BIOSTEST.ARM: build/apps/biostest.elf
build/apps/ABITEST.ARM: build/apps/native_abi.elf
build/apps/phase09/ED.ARM: build/apps/ed.elf
build/apps/phase09/PIP.ARM: build/apps/pip.elf
build/apps/SYNC.ARM: build/apps/sync.elf
build/apps/HELLO.ARM build/apps/THUMB.ARM build/apps/BIOSTEST.ARM build/apps/ABITEST.ARM build/apps/phase09/ED.ARM build/apps/phase09/PIP.ARM build/apps/SYNC.ARM:
	mkdir -p $(@D)
	arm-none-eabi-objcopy -O binary -j .image $< $@
build/test-console: tests/test_console.c bios/console_core.c bios/console.h bios/console_backend.h apps/console_echo.c apps/console_echo.h
	mkdir -p build
	$(CC) -std=c99 -Wall -Wextra -Werror tests/test_console.c bios/console_core.c apps/console_echo.c -o $@
build/test-record-disk: tests/test_record_disk.c bios/record_disk.c bios/record_disk.h tools/host_disk.c tools/host_disk.h build/disks/disk_geometry.h
	$(CC) -std=c99 -Wall -Wextra -Werror -Ibuild/disks tests/test_record_disk.c bios/record_disk.c tools/host_disk.c -o $@
build/test-m3-bios: tests/test_m3_bios.c tests/bios_probe.c tests/bios_probe.h bios/m3_bios.c bios/m3_bios.h bios/console_core.c bios/console.h bios/console_backend.h bios/record_disk.c bios/record_disk.h tools/host_disk.c tools/host_disk.h build/disks/disk_geometry.h
	$(CC) -std=c11 -Wall -Wextra -Werror -Ibuild/disks tests/test_m3_bios.c tests/bios_probe.c bios/m3_bios.c bios/console_core.c bios/record_disk.c tools/host_disk.c -o $@
KEYBOARD_SOURCES = deps/circle/lib/input/keyboardbehaviour.cpp \
                   deps/circle/lib/usb/usbhiddevice.cpp deps/circle/lib/usb/usbkeyboard.cpp
KEYBOARD_PATCHES = vendor/circle-keyboard-repeat.patch vendor/circle-hid-report-failure.patch \
                   vendor/circle-keyboard-release.patch
build/test-keyboard: tests/keyboard/repeat.cpp tests/keyboard/circle_host.h $(KEYBOARD_PATCHES) | bootdir
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Wno-unused-parameter \
		-include tests/keyboard/circle_host.h -idirafter deps/circle/include $< $(KEYBOARD_SOURCES) -o $@
.PHONY: test-keyboard qemu-keyboard
test-keyboard: build/test-keyboard
	./build/test-keyboard
qemu-keyboard: bootdir build/entry.bin
	$(PY) tools/qemu_keyboard.py
test: bootdir build/test-console build/test-record-disk build/test-m3-bios test-keyboard
	$(PY) -m unittest discover -s tests -v
	./build/test-console
build/entry.bin: tests/entry.S
	mkdir -p build
	$(AARCH64_AS) $< -o build/entry.o
	$(AARCH64_OBJCOPY) -O binary build/entry.o $@.tmp
	mv $@.tmp $@
qemu: qemu-boot qemu-console
qemu-boot qemu-console: bootdir build/entry.bin
	$(PY) tools/qemu.py $(@:qemu-%=%)
qemu-storage: bootdir build/entry.bin disks
	PATH="$(CURDIR)/deps/mtools/bin:$$PATH" $(PY) tools/qemu_storage.py
qemu-ccp: bootdir build/entry.bin disks
	PATH="$(CURDIR)/deps/mtools/bin:$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/qemu_ccp.py ccp
qemu-interactive: bootdir build/entry.bin disks apps
	PATH="$(CURDIR)/deps/mtools/bin:$$PATH" $(PY) tools/qemu_ccp.py interactive
qemu-dr-interactive: qemu-interactive
qemu-native: bootdir build/entry.bin disks apps build/apps/ABITEST.ARM
	PATH="$(CURDIR)/deps/mtools/bin:$$PATH" $(PY) tools/qemu_native.py
qemu-utilities: qemu-dr-utilities
qemu-phase09-utilities: bootdir build/entry.bin disks phase09-apps
	PATH="$(CURDIR)/deps/mtools/bin:$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/qemu_utilities.py
qemu-dr-utilities: bootdir build/entry.bin disks apps
	PATH="$(CURDIR)/deps/mtools/bin:$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/qemu_dr_utilities.py
	PATH="$(CURDIR)/deps/mtools/bin:$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/qemu_extra_utilities.py
release: bootdir apps build/apps/ABITEST.ARM
	PATH="$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/release.py stage
release-source:
	$(PY) tools/release.py source
verify:
	PATH="$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/release.py verify $(if $(RELEASE_DIR),"$(RELEASE_DIR)")
qemu-release: build/entry.bin
	PATH="$(CURDIR)/deps/mtools/bin:$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/qemu_release.py $(if $(RELEASE_DIR),"$(RELEASE_DIR)")
clean:
	rm -rf build
	@if test -f deps/circle/Rules.mk; then set -e; \
		for dir in platform/pi3 $(CIRCLE_LIB_DIRS); do $(MAKE) -C "$$dir" clean $(TARGET_FLAGS); done; fi
	rm -f platform/pi3/build_id.h

NATIVE_TOOLS = ASARM.ARM LOARM.ARM ARARM.ARM
.PHONY: native-tools qemu-toolchain
native-tools: $(addprefix build/apps/,$(NATIVE_TOOLS))
apps: native-tools
build/toolchain/%.o: apps/toolchain/%.c $(wildcard apps/toolchain/*.h) apps/arm/utility.h cpm/arm_abi.h
	@mkdir -p $(@D)
	arm-none-eabi-gcc -mcpu=cortex-a53 -marm -Os -std=c11 -Wall -Wextra -Werror -ffreestanding -ffunction-sections -fdata-sections -c $< -o $@
build/apps/ASARM.ARM: build/toolchain/asarm.o
build/apps/LOARM.ARM: build/toolchain/loarm.o build/toolchain/archive.o
build/apps/ARARM.ARM: build/toolchain/ararm.o build/toolchain/archive.o
$(addprefix build/apps/,$(NATIVE_TOOLS)): build/toolchain/common.o build/toolchain/elf.o build/apps/start.o build/apps/utility.o apps/arm/image.ld
	arm-none-eabi-ld --no-warn-rwx-segments --gc-sections -T apps/arm/image.ld $(filter %.o,$^) -o $@.elf
	arm-none-eabi-objcopy -O binary -j .image $@.elf $@
qemu-toolchain: bootdir build/entry.bin disks native-tools build/apps/SYNC.ARM
	PATH="$(CURDIR)/deps/mtools/bin:$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/qemu_toolchain.py
