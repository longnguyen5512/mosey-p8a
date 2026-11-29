# AGENTS.md

This file provides guidance to Antigravity and other AI coding agents when working with code in this repository.

## Overview

mosey-p8a is a Magisk/KernelSU module (MMT-Extended template) that ports Google Quick Share's AirDrop-style transfer (`mosey_server`) to older devices. This checkout is `longnguyen5512/mosey-p8a` (`fork`), forked from `BasGame1/mosey-p8a` (`origin`), with Pixel 5 (`redfin`, kernel `4.19.325`, Snapdragon 765G) fixes. It is used both standalone and as a nested submodule under `../` (Pixelify-Next), whose `beta`/`stable` builds call `build_mosey.sh` to fold this module's output into the Pixelify zip.

User docs: `README.md` and the two `MOSEY_CAPTURE_TEST_SUITE*.md` files.

## Build

The repo root is the module. `build_mosey.sh` and `wonder/build_wonder.sh` are **sourced** (as shell functions), not run directly — `scripts/build_mosey.sh` in the parent Pixelify repo sources them, or you can `source` them in a shell. `build_wonder()` builds the `wonder` kernel module and the `rename_phy` / `mosey_vintf_patch` helpers; `build_mosey()` stages `out/zip/` and `zip_files()` makes `mosey-extended.zip`.

- `wonder_mosey_wild.ko` compiles against a kernel tree via `KDIR` (`make -C $KDIR M=wonder ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-`). For Pixel 5 that is `../../306kernels-redbull` (or wherever the 4.19.325 source is). The committed `.ko` under `system/vendor/lib/modules/` is git-ignored; a built one is picked up if present.
- Helper binaries build with `aarch64-linux-gnu-gcc` (static). If the cross-compiler is missing, those steps are skipped with a warning rather than failing.
- `system/` and `payload/` hold the shipped vendor binaries (`mosey_server`, the Pixel fingerprint XMLs, etc.). There are no tests; this is verified on-device with Quick Share and logcat.

## Pixel 5 invariants

- **`wonder_mosey_wild.c` uses `cfg80211`, not `mac80211`.** The `redbull` kernel sets `CONFIG_CFG80211=y` and disables `CONFIG_MAC80211`, so the phy is created with `wiphy_new_nm(..., "wonder")` + `wiphy_register()`. Keep `customize.sh` accepting `4.19.*`.
- **`mosey_server` must contain no ARMv8.3 PAC instructions.** The 765G is ARMv8.2-A; `retaa` (`0xd65f0bff`) is patched to `ret` (`0xd65f03c0`) in `system/vendor/bin/mosey_server`, or it `SIGILL`s.
- **`mosey_vintf_patch` must special-case only `com.google.pixel.moseyservice`** (29 chars, prefix `com.goog`) when patching `hasAidlInstance` in `servicemanager`. Returning true for every HAL makes `libgui` wait forever on the `IAllocator` AIDL instance instead of the HIDL `@4.0` fallback, which ANRs Play Services.
- `sepolicy.rule` is KernelSU `ksud sepolicy` syntax: no `;`, no `:` between target and class, no `self` (use `mosey_server`), no padding inside `{...}`. Note that "Wild" KSU ignores `type_transition`, so `mosey_server` actually runs in the `su` or `init` domain — hence the duplicate `su`/`init` service_manager rules.
- `customize.sh` must chmod `0755` the helpers (`sqlite3_mosey`, `rename_phy`, `mosey_vintf_patch`), and `service.sh` must run `mosey_vintf_patch` before starting `mosey_server`, after checking `/proc/<pid>/cmdline` so it doesn't double-start.
