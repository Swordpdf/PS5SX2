# PS5SX2 changelog

## 2.63 (vk-285-356) (AI-assisted)

### Firmware support
- Disc helper 171s, installer 1.6 and the small payloads inside the eboot now
  use `ps5/payload-sdk`. Their start-up code knows firmware up to 14.42.
- The new build is verified with the payload SDK's firmware check.
- The release app links RADV from Mesa and the public PS5 Vulkan port.

### Payload tools
- The disc test, disc speed, drive insert, drive probe, drive report, drive
  test, dump speed and optical scan tools now build with the payload SDK from
  `PS5SX2_DEPS/payload-sdk`.
- Each tool runs `check-firmware.sh` after it builds. The build fails when the
  newest firmware constant is missing.

### Build fixes
- Fix the no-data-mount helper build with newer Clang and `-Werror`.
- Use baseline x86-64 compiler-rt builtins for the RADV link. Host Clang
  builtins compiled with `-march=native` used AVX-512 in
  `__cpu_indicator_init`; the PS5 CPU raised `SIGILL` at startup.
- The relaunch test follows the 2.41 guard again. The app itself is unchanged.

### Validation
- Built all nine payload tools, both helper variants, installer 1.6 and the
  RADV app.
- Link checks passed, and the signed eboot passed its integrity check.
- The release files were copied to a PS5 with firmware 14.00.
- The fixed build was launched on the PS5 with firmware 14.00. Startup and the
  game shelf worked and held about 60 fps. Games were not tested yet.
