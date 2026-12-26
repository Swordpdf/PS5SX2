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
- The relaunch test follows the 2.41 guard again. The app itself is unchanged.

### Validation
- Built all nine payload tools, both helper variants, installer 1.6 and the
  RADV app.
- Link checks passed, and the signed eboot passed its integrity check.
- The release files were copied to a PS5 with firmware 14.00.
- The new app was not launched on the console yet. Runtime and game behavior
  on firmware 14.00 are still untested.
