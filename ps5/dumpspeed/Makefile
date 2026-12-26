# PS5 disc read-speed test after the disc_detect payload's DVD path (live-13, AI-assisted). make -> DumpSpeedTest.elf
PS5SX2_DEPS ?= $(HOME)/ps5sx2-build/deps
# 2.63: made by ../payload-sdk/build-payload-sdk.sh (its start-up code knows firmware up to 14.42)
PS5_PAYLOAD_SDK_ELF ?= $(if $(PS5_PAYLOAD_SDK),$(PS5_PAYLOAD_SDK),$(PS5SX2_DEPS)/payload-sdk)
CC := $(PS5_PAYLOAD_SDK_ELF)/bin/prospero-clang
DumpSpeedTest.elf: dumpspeed.c
	$(CC) -std=gnu11 -O2 -Wall -Wextra -Werror -o $@ $<
	bash ../payload-sdk/check-firmware.sh $(PS5_PAYLOAD_SDK_ELF) $@ || { rm -f $@; exit 1; }
clean:
	rm -f DumpSpeedTest.elf
