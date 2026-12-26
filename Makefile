PY = python3
TARGET_FLAGS = RASPPI=3 AARCH=32
.PHONY: all doctor audit kernel bootdir check test qemu clean
all: test qemu
doctor audit:
	$(PY) tools/project.py $@
kernel:
	$(PY) tools/project.py prepare
	$(MAKE) -C deps/circle/lib $(TARGET_FLAGS)
	$(MAKE) -C platform/pi3 $(TARGET_FLAGS)
	$(PY) tools/project.py inspect
bootdir: kernel
	$(PY) tools/project.py stage
check:
	$(PY) tools/project.py check
test: bootdir
	$(PY) -m unittest discover -s tests -v
build/entry.bin: tests/entry.S
	mkdir -p build
	aarch64-linux-gnu-as $< -o build/entry.o
	aarch64-linux-gnu-objcopy -O binary build/entry.o $@
qemu: bootdir build/entry.bin
	$(PY) tools/qemu.py
clean:
	rm -rf build
	if test -f deps/circle/Rules.mk; then $(MAKE) -C platform/pi3 clean $(TARGET_FLAGS) && $(MAKE) -C deps/circle/lib clean $(TARGET_FLAGS); fi
	rm -f platform/pi3/build_id.h
