#!/usr/bin/env bash
# PS5SX2 (2.63, AI-assisted): stops a build whose payload ELF doesn't know the newest firmware of the payload SDK (its start-up code would quit there).
#   ps5/payload-sdk/check-firmware.sh <payload SDK folder> <payload.elf>...
# The start-up code compares the console's firmware with each version it has offsets for: the newest one (PS5SX2-firmwares.txt, 0x14420000 = 14.42)
# has to be in the ELF as a 32-bit constant.
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
sdk=${1:?usage: check-firmware.sh <payload SDK folder> <payload.elf>...}
shift
[[ -f $sdk/PS5SX2-firmwares.txt ]] || { echo "error: $sdk is not made by ps5/payload-sdk/build-payload-sdk.sh" >&2; exit 1; }
python3 -I - "$sdk/PS5SX2-firmwares.txt" "$@" <<'EOF'
import struct, sys
newest = max(int(l, 16) for l in open(sys.argv[1]) if l.strip())
name = "%x.%02x" % (newest >> 24, (newest >> 16) & 0xFF)
for p in sys.argv[2:]:
    if struct.pack("<I", newest) not in open(p, "rb").read():
        sys.exit("error: %s doesn't know firmware %s: it was not linked with this SDK's start-up code" % (p, name))
    print("%s: knows firmware up to %s" % (p.rsplit("/", 1)[-1], name))
EOF
