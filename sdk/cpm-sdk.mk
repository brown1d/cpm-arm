# SPDX-License-Identifier: GPL-3.0-or-later
SDK := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))
ARM_PREFIX ?= arm-none-eabi-
APP ?= SAMPLE
SOURCE ?= $(SDK)sample.c
OBJECTS ?= $(APP).O HELPER.O
COMMON = -mcpu=cortex-a53 -marm -mfloat-abi=soft -ffreestanding -fno-builtin \
         -fno-stack-protector -fno-common -fno-pic -fno-pie -fno-lto -fno-unwind-tables \
         -fno-asynchronous-unwind-tables -ffunction-sections -fdata-sections -nostdinc -I$(SDK)include
.PHONY: all
all: $(APP).ARM
$(APP).O: $(SOURCE)
	$(ARM_PREFIX)gcc $(COMMON) -Os -std=c11 -c $< -o $@
HELPER.O: $(SDK)HELPER.C $(SDK)DEMO.H
	$(ARM_PREFIX)gcc $(COMMON) -Os -std=c11 -x c -c $< -o $@
$(APP).ELF: $(OBJECTS) $(SDK)CRT0.O $(SDK)HEAD.O $(SDK)CLIB.A $(SDK)cpm.ld
	$(ARM_PREFIX)ld --no-warn-rwx-segments --gc-sections -T $(SDK)cpm.ld -Map=$(APP).MAP \
		$(SDK)HEAD.O $(SDK)CRT0.O $(OBJECTS) $(SDK)CLIB.A -o $@
$(APP).ARM: $(APP).ELF
	$(ARM_PREFIX)objcopy -O binary -j .image $< $@
