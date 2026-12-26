# PS5SX2 disc-auto daemon (live-12, AI-assisted). make -> DiscLaunch.elf
# Send once via the console's ELF loader (port 9021) and leave it running: a PS2 DVD put in
# starts its game in PS5SX2 (dumping it first when needed). See disc_launch.c.
# libSceSystemService is NOT linked — it is dlopen'd at runtime to avoid a hard
# NEEDED entry that the ELF loader process may not satisfy.
PS5SX2_DEPS ?= $(HOME)/ps5sx2-build/deps
# 2.63: made by ../payload-sdk/build-payload-sdk.sh (its start-up code knows firmware up to 14.42)
PS5_PAYLOAD_SDK ?= $(if $(PS5_PAYLOAD_SDK_ELF),$(PS5_PAYLOAD_SDK_ELF),$(PS5SX2_DEPS)/payload-sdk)
CC  := $(PS5_PAYLOAD_SDK)/bin/prospero-clang
LIB := $(PS5_PAYLOAD_SDK)/target/lib
DiscLaunch.elf: disc_launch.c disc_hash.c disc_hash.h disc_fastread.h disc_switch.h disc_compat.h
	$(CC) -std=gnu11 -O2 -Wall -Wextra -Werror -o $@ disc_launch.c disc_hash.c \
	    -L$(LIB)
	bash ../payload-sdk/check-firmware.sh $(PS5_PAYLOAD_SDK) $@ || { rm -f $@; exit 1; }
clean:
	rm -f DiscLaunch.elf
