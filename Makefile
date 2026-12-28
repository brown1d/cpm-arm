PY = python3
ifneq ($(BASE_ONLY),1)
OPTIONAL_GAMES = games
OPTIONAL_EDITOR = microemacs
OPTIONAL_BASIC = basic
endif
# Use the Pi 3 system timer on hardware and under QEMU.
# Circle consumes the kernel reservation in both startup.S and its C++ memory
# code. The linker independently limits the actual image to below the TPA.
TARGET_FLAGS = RASPPI=3 AARCH=32 OPTIMIZE="-O2 -DKERNEL_MAX_SIZE=0x01400000 -DCPM_RESIDENT_MONITOR" \
               EXTRAINCLUDE="-DNO_PHYSICAL_COUNTER -DNO_SDHOST -DDEFAULT_KEYMAP='\"US\"' -I$(CURDIR)/platform/pi3/libc"
CIRCLE_LIB_DIRS = deps/circle/lib deps/circle/lib/usb deps/circle/lib/input deps/circle/lib/fs deps/circle/lib/net deps/circle/lib/sched \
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
build/dr-apps/ed.c build/dr-apps/pip.c: build/dr-apps/%.c: apps/arm/dr-%.patch build/dr-apps/input | m3-input
	$(PY) tools/project.py prepare-dr-app $*
build/dr-apps/ed.o build/dr-apps/pip.o: build/dr-apps/%.o: build/dr-apps/%.c apps/arm/dr_runtime.h | m3-input
	arm-none-eabi-gcc $(DR_FLAGS) -O0 -include apps/arm/dr_runtime.h -Dsetjmp=dr_setjmp -Dlongjmp=dr_longjmp -c $< -o $@
build/dr-apps/stat.o build/dr-apps/qsort.o: build/dr-apps/%.o: build/dr-apps/input | m3-input
	arm-none-eabi-gcc $(DR_FLAGS) -O0 -c $(DR_SRC)/$*.c -o $@
build/dr-apps/runtime.o: apps/arm/dr_runtime.c cpm/arm_abi.h cpm/aux_abi.h build/dr-apps/input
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
build/dr-apps/DDT.ARM: build/dr-apps/ddt.o build/toolchain/arm_image.o build/toolchain/common.o build/toolchain/elf.o
build/dr-apps/ddt.o: cpm/arm_image.h cpm/arm_debug.h apps/toolchain/elf.h apps/toolchain/common.h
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
build/test-record-disk: tests/test_record_disk.c bios/record_disk.c bios/terminal_config.c bios/terminal.h bios/record_disk.h tools/host_disk.c tools/host_disk.h build/disks/disk_geometry.h
	$(CC) -std=c99 -Wall -Wextra -Werror -Ibuild/disks tests/test_record_disk.c bios/record_disk.c bios/terminal_config.c tools/host_disk.c -o $@
build/test-m3-bios: tests/test_m3_bios.c tests/bios_probe.c tests/bios_probe.h cpm/clock.c bios/m3_bios.c bios/m3_bios.h bios/console_core.c bios/console.h bios/console_backend.h bios/record_disk.c bios/terminal_config.c bios/terminal.h bios/record_disk.h tools/host_disk.c tools/host_disk.h build/disks/disk_geometry.h
	$(CC) -std=c11 -Wall -Wextra -Werror -Ibuild/disks tests/test_m3_bios.c tests/bios_probe.c cpm/clock.c bios/m3_bios.c bios/console_core.c bios/record_disk.c bios/terminal_config.c tools/host_disk.c -o $@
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
	PATH="$(CURDIR)/deps/mtools/bin:$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/qemu_storage.py
qemu-ccp: bootdir build/entry.bin disks
	PATH="$(CURDIR)/deps/mtools/bin:$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/qemu_ccp.py ccp
qemu-interactive: bootdir build/entry.bin disks apps $(OPTIONAL_GAMES) $(OPTIONAL_EDITOR) $(OPTIONAL_BASIC)
	PATH="$(CURDIR)/deps/mtools/bin:$$PATH" CPM_MICROEMACS=$(if $(OPTIONAL_EDITOR),1,0) $(PY) tools/qemu_ccp.py $(if $(OPTIONAL_GAMES),interactive-games $(if $(GAMES_DISK),"$(GAMES_DISK)"),interactive)
qemu-dr-interactive: qemu-interactive
qemu-native: bootdir build/entry.bin disks apps build/apps/ABITEST.ARM
	PATH="$(CURDIR)/deps/mtools/bin:$$PATH" $(PY) tools/qemu_native.py
qemu-utilities: qemu-dr-utilities
qemu-phase09-utilities: bootdir build/entry.bin disks phase09-apps
	PATH="$(CURDIR)/deps/mtools/bin:$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/qemu_utilities.py
qemu-dr-utilities: bootdir build/entry.bin disks apps
	PATH="$(CURDIR)/deps/mtools/bin:$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/qemu_dr_utilities.py
	PATH="$(CURDIR)/deps/mtools/bin:$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/qemu_extra_utilities.py
release: bootdir apps sdk build/apps/ABITEST.ARM $(OPTIONAL_GAMES) $(OPTIONAL_EDITOR) $(OPTIONAL_BASIC)
	PATH="$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/release.py stage $(if $(OPTIONAL_GAMES),,--base-only)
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

NATIVE_TOOLS = ASARM.ARM LOARM.ARM ARARM.ARM SIZEARM.ARM RELOC.ARM
.PHONY: native-tools qemu-toolchain
native-tools: $(addprefix build/apps/,$(NATIVE_TOOLS))
apps: native-tools native-cc
build/toolchain/%.o: apps/toolchain/%.c $(wildcard apps/toolchain/*.h) apps/arm/utility.h cpm/arm_abi.h cpm/arm_image.h
	@mkdir -p $(@D)
	arm-none-eabi-gcc -mcpu=cortex-a53 -marm -Os -std=c11 -Wall -Wextra -Werror -ffreestanding -ffunction-sections -fdata-sections -c $< -o $@
build/apps/ASARM.ARM: build/toolchain/asarm.o
build/apps/LOARM.ARM: build/toolchain/loarm.o build/toolchain/archive.o build/toolchain/arm_image.o
build/apps/SIZEARM.ARM: build/toolchain/sizearm.o build/toolchain/archive.o build/toolchain/arm_image.o
build/apps/RELOC.ARM: build/toolchain/reloc.o build/toolchain/arm_image.o
build/toolchain/arm_image.o: cpm/arm_image.c cpm/arm_image.h cpm/arm_abi.h
	@mkdir -p $(@D)
	arm-none-eabi-gcc -mcpu=cortex-a53 -marm -Os -std=c11 -Wall -Wextra -Werror -ffreestanding -ffunction-sections -fdata-sections -c $< -o $@
build/apps/ARARM.ARM: build/toolchain/ararm.o build/toolchain/archive.o
$(addprefix build/apps/,$(NATIVE_TOOLS)): build/toolchain/common.o build/toolchain/elf.o build/apps/start.o build/apps/utility.o apps/arm/image.ld
	arm-none-eabi-ld --no-warn-rwx-segments --gc-sections -T apps/arm/image.ld $(filter %.o,$^) -o $@.elf
	arm-none-eabi-objcopy -O binary -j .image $@.elf $@
qemu-toolchain: bootdir build/entry.bin disks native-tools build/apps/SYNC.ARM
	PATH="$(CURDIR)/deps/mtools/bin:$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/qemu_toolchain.py
.PHONY: qemu-devtools
qemu-devtools: bootdir build/entry.bin disks apps
	PATH="$(CURDIR)/deps/mtools/bin:$$PATH" $(PY) tools/qemu_devtools.py

SDK_FLAGS = -mcpu=cortex-a53 -marm -mfloat-abi=soft -Os -std=c11 -Wall -Wextra -Werror \
            -ffreestanding -fno-builtin -fno-common -fno-pic -fno-pie -fno-lto \
            -fno-unwind-tables -fno-asynchronous-unwind-tables -ffunction-sections -fdata-sections \
            -nostdinc -Isdk/include
SDK_OBJECTS = $(addprefix build/sdk/,start.o memory.o strings.o files.o number.o float.o format.o fmtfloat.o scan.o locale.o aeabi.o utility.o)
.PHONY: sdk
sdk: build/sdk/CLIB.A build/sdk/CRT0.O build/sdk/HEAD.O
	$(PY) tools/sdk.py
build/sdk/files.o: build/disks/disk_geometry.h
build/sdk/files.o: SDK_FLAGS += -Ibuild/disks
build/sdk/%.o: sdk/%.c sdk/runtime.h $(wildcard sdk/include/*.h) apps/arm/utility.h cpm/arm_abi.h
	@mkdir -p $(@D)
	arm-none-eabi-gcc $(SDK_FLAGS) -c $< -o $@
build/sdk/utility.o: apps/arm/utility.c apps/arm/utility.h cpm/arm_abi.h $(wildcard sdk/include/*.h)
	@mkdir -p $(@D)
	arm-none-eabi-gcc $(SDK_FLAGS) -c $< -o $@
build/sdk/aeabi.o: sdk/aeabi.S
	@mkdir -p $(@D)
	arm-none-eabi-gcc -mcpu=cortex-a53 -marm -mfloat-abi=soft -c $< -o $@
build/sdk/%.O: sdk/%.S
	@mkdir -p $(@D)
	arm-none-eabi-gcc -mcpu=cortex-a53 -marm -mfloat-abi=soft -c $< -o $@
build/sdk/CLIB.A: $(SDK_OBJECTS)
	rm -f $@.tmp
	arm-none-eabi-ar rcD $@.tmp $(SDK_OBJECTS)
	mv $@.tmp $@

TCC_SDK_FLAGS = $(filter-out -Wall -Wextra -Werror -std=c11,$(SDK_FLAGS)) -std=gnu11 \
                -Isdk/tccport -Ibuild/tinycc-src -DCPM_TCC -DONE_SOURCE=1
.PHONY: native-cc
native-cc: build/apps/CC.ARM
build/tinycc-src/stamp: vendor/tinycc-0.9.27.tgz vendor/tinycc-cpm.patch tools/tinycc.py
	@mkdir -p build
	$(PY) tools/tinycc.py
build/sdk/tinycc.o: build/tinycc-src/stamp $(wildcard sdk/tccport/*.h sdk/tccport/sys/*.h sdk/include/*.h)
	@mkdir -p $(@D)
	arm-none-eabi-gcc $(TCC_SDK_FLAGS) -c build/tinycc-src/libtcc.c -o $@
build/sdk/cc.o build/sdk/bridge.o: build/sdk/%.o: sdk/tccport/%.c build/tinycc-src/stamp $(wildcard sdk/tccport/*.h sdk/include/*.h)
	@mkdir -p $(@D)
	arm-none-eabi-gcc $(TCC_SDK_FLAGS) -c $< -o $@
build/sdk/jump.o: sdk/tccport/jump.S
	@mkdir -p $(@D)
	arm-none-eabi-gcc -mcpu=cortex-a53 -marm -mfloat-abi=soft -c $< -o $@
build/apps/CC.ARM: build/sdk/HEAD.O build/sdk/CRT0.O build/sdk/cc.o build/sdk/tinycc.o build/sdk/bridge.o build/sdk/jump.o build/sdk/CLIB.A sdk/cpm.ld
	@mkdir -p $(@D)
	arm-none-eabi-ld --no-warn-rwx-segments --gc-sections -T sdk/cpm.ld $(filter-out sdk/cpm.ld,$^) \
		`arm-none-eabi-gcc -mcpu=cortex-a53 -marm -mfloat-abi=soft -print-libgcc-file-name` -o $@.elf
	arm-none-eabi-objcopy -O binary -j .image $@.elf $@
.PHONY: sdk-test qemu-sdk
sdk-test: sdk
	@mkdir -p build/sdk-test
	$(MAKE) -C build/sdk-test -f ../sdk/cpm-sdk.mk
qemu-sdk: bootdir build/entry.bin disks native-tools native-cc sdk-test build/apps/SYNC.ARM
	PATH="$(CURDIR)/deps/mtools/bin:$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/qemu_sdk.py

CONTAINER ?= docker
.PHONY: sdk-container
sdk-container: sdk
	@mkdir -p build/ctnsdk
	$(CONTAINER) build -f sdk/Dockerfile -t cpm-arm-sdk:16.2.0 sdk
	$(CONTAINER) run --rm --network none -v "$(CURDIR)/build/sdk:/sdk:ro" \
		-v "$(CURDIR)/build/ctnsdk:/out" cpm-arm-sdk:16.2.0

TERMINAL_APPS = build/apps/TERM.ARM build/apps/TERMTEST.ARM
apps: $(TERMINAL_APPS)
build/apps/term.o: apps/arm/term.c apps/arm/utility.h cpm/terminal_abi.h
	@mkdir -p $(@D)
	arm-none-eabi-gcc -mcpu=cortex-a53 -marm -Os -std=c11 -Wall -Wextra -Werror -ffreestanding -ffunction-sections -fdata-sections -c $< -o $@
build/apps/TERM.ARM: build/apps/term.o build/apps/start.o build/apps/utility.o apps/arm/image.ld
	arm-none-eabi-ld --no-warn-rwx-segments --gc-sections -T apps/arm/image.ld $(filter %.o,$^) -o $@.elf
	arm-none-eabi-objcopy -O binary -j .image $@.elf $@

.PHONY: test-terminal
test-terminal: build/test-terminal
	./build/test-terminal
build/test-terminal: tests/test_terminal.c bios/terminal.c bios/terminal_config.c bios/terminal.h bios/record_disk.c bios/record_disk.h cpm/terminal_abi.h build/disks/disk_geometry.h
	$(CC) -std=c11 -Wall -Wextra -Werror -Ibuild/disks $(filter %.c,$^) -o $@
test: test-terminal

build/apps/terminal_probe.o: tests/terminal_probe.c apps/arm/utility.h cpm/terminal_abi.h
	@mkdir -p $(@D)
	arm-none-eabi-gcc -mcpu=cortex-a53 -marm -Os -std=c11 -Wall -Wextra -Werror -ffreestanding -ffunction-sections -fdata-sections -c $< -o $@
build/apps/TERMTEST.ARM: build/apps/terminal_probe.o build/apps/start.o build/apps/utility.o apps/arm/image.ld
	arm-none-eabi-ld --no-warn-rwx-segments --gc-sections -T apps/arm/image.ld $(filter %.o,$^) -o $@.elf
	arm-none-eabi-objcopy -O binary -j .image $@.elf $@

.PHONY: qemu-terminal
qemu-terminal: bootdir build/entry.bin disks $(TERMINAL_APPS)
	PATH="$(CURDIR)/deps/mtools/bin:$$PATH" $(PY) tools/qemu_terminal.py

FROTZ_INPUT = vendor/frotz-2.55.tar.gz
FROTZ_DIR = build/frotz/frotz-2.55
FROTZ_OBJECTS = $(addprefix build/frotz/,buffer.o err.o fastmem.o files.o hotkey.o input.o main.o math.o missing.o object.o process.o quetzal.o random.o redirect.o screen.o sound.o stream.o table.o text.o variable.o)
FROTZ_FLAGS = $(filter-out -Werror,$(SDK_FLAGS)) -DNO_BLORB -DNO_STRDUP -D__UNIX_PORT_FILE \
              -include stdbool.h -include string.h -I$(FROTZ_DIR)/src/common

.PHONY: frotz
frotz: build/frotz/FROTZ.ARM

build/frotz/source: $(FROTZ_INPUT) apps/frotz/upstream.patch tools/games.py
	$(PY) tools/games.py prepare
build/frotz/%.o: build/frotz/source $(wildcard sdk/include/*.h)
	arm-none-eabi-gcc $(FROTZ_FLAGS) -c $(FROTZ_DIR)/src/common/$*.c -o $@
build/frotz/cpm.o: apps/frotz/cpm.c build/frotz/source cpm/terminal_abi.h $(wildcard sdk/include/*.h)
	arm-none-eabi-gcc $(FROTZ_FLAGS) -Werror -c $< -o $@
build/frotz/FROTZ.ARM: build/sdk/HEAD.O build/sdk/CRT0.O build/frotz/cpm.o $(FROTZ_OBJECTS) build/sdk/CLIB.A sdk/cpm.ld
	arm-none-eabi-ld --gc-sections -T sdk/cpm.ld -Map $@.map $(filter-out sdk/cpm.ld,$^) -o $@.elf
	arm-none-eabi-objcopy -O binary -j .image $@.elf $@

.PHONY: games games-disk check-games qemu-games games-hitch
games: frotz
	$(PY) tools/games.py stories
games-disk: games
	$(PY) tools/games.py stage
check-games: games
	PATH="$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/games.py check
games-hitch: $(if $(GAMES_DISK),,games)
	PATH="$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/games.py hitch "$(STORY)" $(if $(GAMES_DISK),"$(GAMES_DISK)")
qemu-games: bootdir build/entry.bin disks games
	PATH="$(CURDIR)/deps/mtools/bin:$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/qemu_games.py

MICROEMACS_ARCHIVE = vendor/microemacs-3.6.tar.gz
MICROEMACS_DIR = build/microemacs/source-tree
MICROEMACS_OBJECTS = $(addprefix build/microemacs/,basic.o bind.o buffer.o display.o file.o line.o main.o random.o region.o search.o window.o word.o)
MICROEMACS_FLAGS = $(filter-out -Werror -std=c11,$(SDK_FLAGS)) -std=gnu11 -DCPM=1 \
                   -I$(MICROEMACS_DIR) -include apps/microemacs/port.h \
                   -Wno-implicit-function-declaration -Wno-implicit-int -Wno-return-type \
                   -Wno-unused-parameter -Wno-sign-compare -Wno-strict-prototypes -Wno-missing-parameter-type

.PHONY: microemacs
microemacs: build/microemacs/EMACS.ARM

build/microemacs/source: $(MICROEMACS_ARCHIVE) apps/microemacs/upstream.patch tools/microemacs.py
	$(PY) tools/microemacs.py prepare
$(MICROEMACS_OBJECTS): build/microemacs/%.o: build/microemacs/source apps/microemacs/port.h $(wildcard sdk/include/*.h)
	arm-none-eabi-gcc $(MICROEMACS_FLAGS) -c $(MICROEMACS_DIR)/$*.c -o $@
build/microemacs/terminal.o build/microemacs/files.o: build/microemacs/%.o: apps/microemacs/%.c apps/microemacs/port.h build/microemacs/source cpm/terminal_abi.h $(wildcard sdk/include/*.h)
	arm-none-eabi-gcc $(SDK_FLAGS) -I$(MICROEMACS_DIR) -Wno-strict-prototypes -c $< -o $@
build/microemacs/EMACS.ARM: build/sdk/HEAD.O build/sdk/CRT0.O $(MICROEMACS_OBJECTS) build/microemacs/terminal.o build/microemacs/files.o build/sdk/CLIB.A sdk/cpm.ld
	arm-none-eabi-ld --gc-sections -T sdk/cpm.ld -Map $@.map $(filter-out sdk/cpm.ld,$^) -o $@.elf
	arm-none-eabi-objcopy -O binary -j .image $@.elf $@

.PHONY: apps-disk check-microemacs qemu-microemacs
apps-disk: microemacs basic
	PATH="$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/microemacs.py stage $(if $(APPS_DISK),"$(APPS_DISK)") --with-basic $(if $(filter 1,$(REPLACE)),--replace)
check-microemacs: microemacs build/microemacs/test-keys
	./build/microemacs/test-keys
	PATH="$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/microemacs.py check
qemu-microemacs: bootdir build/entry.bin disks microemacs build/apps/TERM.ARM
	PATH="$(CURDIR)/deps/mtools/bin:$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/qemu_microemacs.py
build/microemacs/test-keys: tests/test_microemacs_keys.c apps/microemacs/terminal.c apps/microemacs/port.h cpm/terminal_abi.h build/microemacs/source
	$(CC) -std=c11 -Wall -Wextra -Werror -Wno-strict-prototypes -I$(MICROEMACS_DIR) -o $@ tests/test_microemacs_keys.c apps/microemacs/terminal.c

.PHONY: qemu-aux
qemu-aux: bootdir build/entry.bin disks apps
	PATH="$(CURDIR)/deps/mtools/bin:$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/qemu_aux.py

.PHONY: basic check-basic qemu-basic
basic: build/basic/BASIC.ARM
build/basic/basic.o: apps/basic/basic.c cpm/terminal_abi.h $(wildcard sdk/include/*.h)
	mkdir -p build/basic
	arm-none-eabi-gcc $(SDK_FLAGS) -c $< -o $@
build/basic/BASIC.ARM: build/sdk/HEAD.O build/sdk/CRT0.O build/basic/basic.o build/sdk/CLIB.A sdk/cpm.ld
	arm-none-eabi-ld --gc-sections --no-warn-rwx-segments -T sdk/cpm.ld -Map $@.map \
		$(filter-out sdk/cpm.ld,$^) \
		`arm-none-eabi-gcc -mcpu=cortex-a53 -marm -mfloat-abi=soft -print-libgcc-file-name` -o $@.elf
	arm-none-eabi-objcopy -O binary -j .image $@.elf $@

check-basic: basic
	PATH="$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/basic.py
qemu-basic: bootdir build/entry.bin disks basic
	PATH="$(CURDIR)/deps/mtools/bin:$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/qemu_basic.py

.PHONY: qemu-monitor
qemu-monitor: bootdir build/entry.bin disks
	PATH="$(CURDIR)/deps/mtools/bin:$$PATH" $(PY) tools/qemu_monitor.py

build/monitor/spin.o build/monitor/thumbspin.o: tests/monitor_spin.S apps/arm/header.inc cpm/arm_abi.h
	mkdir -p $(@D)
	arm-none-eabi-gcc -mcpu=cortex-a53 $(if $(filter %/thumbspin.o,$@),-DCPM_APP_THUMB) -c $< -o $@
build/monitor/%.ARM: build/monitor/%.o apps/arm/image.ld
	arm-none-eabi-ld --no-warn-rwx-segments -T apps/arm/image.ld $< -o $@.elf
	arm-none-eabi-objcopy -O binary -j .image $@.elf $@
build/monitor/netprobe.o: tests/net_probe.c $(wildcard sdk/include/*.h)
	mkdir -p $(@D)
	arm-none-eabi-gcc $(SDK_FLAGS) -c $< -o $@
build/monitor/netprobe.ARM: build/sdk/HEAD.O build/sdk/CRT0.O build/monitor/netprobe.o build/sdk/CLIB.A sdk/cpm.ld
	arm-none-eabi-ld --gc-sections --no-warn-rwx-segments -T sdk/cpm.ld $(filter-out sdk/cpm.ld,$^) -o $@.elf
	arm-none-eabi-objcopy -O binary -j .image $@.elf $@

qemu-monitor: build/monitor/spin.ARM build/monitor/thumbspin.ARM build/monitor/netprobe.ARM

.PHONY: qemu-network
qemu-network: bootdir build/entry.bin disks build/monitor/netprobe.ARM
	PATH="$(CURDIR)/deps/mtools/bin:$$PATH" $(PY) tools/qemu_network.py

.PHONY: test-z80 qemu-z80
build/test-z80: tests/z80_core.c cpm/z80core/z80emu.c $(wildcard cpm/z80core/*.h)
	mkdir -p build
	$(CC) -std=c11 -O2 -Wall -Wextra -Wno-unused-parameter $< cpm/z80core/z80emu.c -o $@
test-z80: build/test-z80
	./build/test-z80
test: test-z80
qemu-z80: bootdir build/entry.bin disks build/apps/HELLO.ARM
	PATH="$(CURDIR)/deps/mtools/bin:$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/qemu_z80.py
