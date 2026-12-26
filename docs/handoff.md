# Local handoff after 0.2

The user wants to develop a self-booting CP/M system for Raspberry Pi 3B/3B+ in local Codex on a Mac. The long-term goal is a direct A> prompt, native ARM programs and CP/M-80 compatibility. Use QEMU throughout. GitHub was considered and then dropped in favor of local Git. No remote or credentials are needed.

## What exists

Commit d161ede is the original phases 01 and 02 bootstrap. The subsequent compiler update pins both C and C++ to the user-requested 16.2.0. See docs/plan.md for the original ten tasks and docs/progress.md for the source audit, exact upstream pins and verification. The reference log is prebuilt/uart.log. The kernel currently prints READY and halts. There is no CP/M prompt yet. CP/M-M3 was audited, not linked. Its optional source download is separate from the offline build.

Circle initializes the Pi 3 in 32-bit mode. Register CDeviceNameService before initializing the PL011 serial port or startup can halt before the first message. UART0 on GPIO14/15 uses 115200 8N1. QEMU uses qemu-system-aarch64 with raspi3b and tests/entry.S to park secondary cores and enter AArch32 at 0x8000. This runs the same staged kernel as the Pi. QEMU bypasses the Pi firmware and FAT card boot. The working reference reports 1024 MiB total and 960 MiB ARM. Physical cold boot and all physical I/O remain unverified.

## First local session

1. Confirm the checkout, branch, Git status and project instructions. Inspect the host and available tools before installing anything. The previous temporary Linux SDK, shell environment and chat history are outside Git.
2. Run make clean when upgrading, then make doctor, make test and make qemu. Use arm-none-eabi-gcc and arm-none-eabi-g++ 16.2.0. The tested Linux build uses Debian 13, the Homebrew cross-compiler, binutils 2.44, Python 3.12+ and QEMU 10.0.13. The Makefile expects Linux cross-tool names. A Debian VM with this folder mounted is a fallback on Apple Silicon. Keep the code in the Mac checkout. Do not silently change compiler pins to pass the checks.
3. Phase 03 is next. Read its acceptance criteria. Implement the C console API, HDMI text, USB keyboard and UART fallback. Use a temporary echo loop. Add host tests and extend the QEMU harness to send and verify serial input after READY. The current harness terminates on READY, so preserve a separate boot regression. Document how to run the interactive console and distinguish simulated tests from physical checks.

## Proposed architecture after phase 03

Keep FAT32 below a virtual disk interface. Start with four 8 MiB disk images A through D and a proposed 16 MiB transient program area. Use the audited C sources for BIOS integration, BDOS and CCP porting where feasible. Reserve .ARM for native programs and .COM for later Z80 emulation. M3 .com files in the upstream tree may be native M3 binaries. The first operating milestone includes DIR, TYPE, a native hello program, ED, PIP and persistence after sync and cold boot. Extra disks, RAM disk, networking and Z80 guest compatibility follow later.

This is a summary of the engineering conversation, not a verbatim transcript. The original chat remains the reference for earlier discussion.
