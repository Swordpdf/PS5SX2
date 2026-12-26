# PS5 disc drive insert test payload (AI-assisted). make -> DriveInsert.elf, for the console's ELF loader.
PS5SX2_DEPS ?= $(HOME)/ps5sx2-build/deps
# 2.63: made by ../payload-sdk/build-payload-sdk.sh (its start-up code knows firmware up to 14.42)
PS5_PAYLOAD_SDK_ELF ?= $(if $(PS5_PAYLOAD_SDK),$(PS5_PAYLOAD_SDK),$(PS5SX2_DEPS)/payload-sdk)
CC := $(PS5_PAYLOAD_SDK_ELF)/bin/prospero-clang
DriveInsert.elf: driveinsert.c
	$(CC) -std=gnu11 -O2 -Wall -Wextra -Werror -o $@ $<
	bash ../payload-sdk/check-firmware.sh $(PS5_PAYLOAD_SDK_ELF) $@ || { rm -f $@; exit 1; }
clean:
	rm -f DriveInsert.elf
