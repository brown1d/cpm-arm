PY = python3
# Use the Pi 3 system timer on hardware and under QEMU.
TARGET_FLAGS = RASPPI=3 AARCH=32 EXTRAINCLUDE=-DNO_PHYSICAL_COUNTER
CIRCLE_LIB_DIRS = deps/circle/lib deps/circle/lib/usb deps/circle/lib/input deps/circle/lib/fs

ifeq ($(shell uname -s),Darwin)
AARCH64_AS ?= xcrun clang --target=aarch64-linux-gnu -c
AARCH64_OBJCOPY ?= $(shell brew --prefix binutils)/bin/gobjcopy
else
AARCH64_AS ?= aarch64-linux-gnu-as
AARCH64_OBJCOPY ?= aarch64-linux-gnu-objcopy
endif

.PHONY: all doctor audit kernel bootdir check disks check-disks test qemu qemu-boot qemu-console qemu-interactive clean
all: test qemu
doctor:
	$(PY) tools/project.py doctor "$(AARCH64_AS)" "$(AARCH64_OBJCOPY)"
audit:
	$(PY) tools/project.py $@
kernel:
	$(PY) tools/project.py prepare
	@set -e; for dir in $(CIRCLE_LIB_DIRS); do $(MAKE) -C "$$dir" $(TARGET_FLAGS); done
	$(MAKE) -C platform/pi3 $(TARGET_FLAGS)
	$(PY) tools/project.py inspect
bootdir: kernel
	$(PY) tools/project.py stage
check:
	$(PY) tools/project.py check
disks:
	$(PY) tools/disks.py generate
check-disks: disks
	PATH="$(CURDIR)/deps/cpmtools/bin:$$PATH" $(PY) tools/disks.py verify
build/test-console: tests/test_console.c bios/console_core.c bios/console.h bios/console_backend.h apps/console_echo.c apps/console_echo.h
	mkdir -p build
	$(CC) -std=c99 -Wall -Wextra -Werror tests/test_console.c bios/console_core.c apps/console_echo.c -o $@
test: bootdir build/test-console
	$(PY) -m unittest discover -s tests -v
	./build/test-console
build/entry.bin: tests/entry.S
	mkdir -p build
	$(AARCH64_AS) $< -o build/entry.o
	$(AARCH64_OBJCOPY) -O binary build/entry.o $@.tmp
	mv $@.tmp $@
qemu: qemu-boot qemu-console
qemu-boot qemu-console qemu-interactive: bootdir build/entry.bin
	$(PY) tools/qemu.py $(@:qemu-%=%)
clean:
	rm -rf build
	@if test -f deps/circle/Rules.mk; then set -e; \
		for dir in platform/pi3 $(CIRCLE_LIB_DIRS); do $(MAKE) -C "$$dir" clean $(TARGET_FLAGS); done; fi
	rm -f platform/pi3/build_id.h
