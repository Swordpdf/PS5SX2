# The payload SDK

PS5SX2's payload ELFs run outside the app: the disc helper, the four small ones inside the eboot (notifications, the PS5's keyboard, the
texture packs' writer, the return to the menu) and the installer. Each carries the start-up code of the
[ps5-payload-dev SDK](https://github.com/ps5-payload-dev/sdk), which quits at once on a firmware it has no kernel offsets for. SDK v0.42,
used until 2.62, knows firmware up to 13.60, so on 14.00 and later none of them ran.

`build-payload-sdk.sh` makes the SDK they are built with since 2.63:

- the v0.50 release;
- `crt1.o` built from the SDK's main branch at `dfcd88c` (firmware 14.23, 14.40 and 14.42; everything that changed since v0.50 is in `crt/`);
- `crt-iommu-on-demand.patch`: since v0.43 the start-up code searches kernel memory for the IOMMU's data at every start, on every firmware,
  and quits when it doesn't find it. Nothing in PS5SX2 uses it, and the small payloads start often, so the search runs on first use.

```sh
ps5/payload-sdk/build-payload-sdk.sh "$PS5SX2_DEPS/payload-sdk"
```

`PS5_PAYLOAD_SDK_ELF` names another folder. `check-firmware.sh` runs on every payload ELF as it is built and stops the build when one doesn't
know the newest firmware. The app's own code is still compiled with `deps/sdk285`: it has none of the SDK's kernel code.
