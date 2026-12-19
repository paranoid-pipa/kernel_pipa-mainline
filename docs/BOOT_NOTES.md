# Boot Notes — Xiaomi Pad 6 (`pipa`) ACK 6.18

## Toolchain & Build Commands
- **Clang/LLVM:** `~/toolchain/clang-r614150/bin` (`LLVM=1`, `LD=ld.lld`)
- **Local Build (Server / Direct):**
  ```bash
  cd pipa_kernel_618
  PATH="$HOME/toolchain/clang-r614150/bin:$PATH" KBUILD_BUILD_TIMESTAMP='' \
    make -j"$(nproc)" O=out ARCH=arm64 LLVM=1 CC="ccache clang" LD=ld.lld pipa_defconfig
  PATH="$HOME/toolchain/clang-r614150/bin:$PATH" KBUILD_BUILD_TIMESTAMP='' \
    make -j"$(nproc)" O=out ARCH=arm64 LLVM=1 CC="ccache clang" LD=ld.lld Image.gz dtbs
  ```
## Output Artifacts (Verified Built 2026-12-18)
- `pipa_kernel_618/out/arch/arm64/boot/Image.gz` (`16M`, uncompressed `Image` `38M`)
- `pipa_kernel_618/out/arch/arm64/boot/dts/qcom/sm8250-xiaomi-pipa.dtb` (`161K`)

## Kernel Command Line & Bootconfig Notes
- `pipa_defconfig` built-in `CONFIG_CMDLINE` (`CONFIG_CMDLINE_EXTEND=y`):
  `console=ttynull stack_depot_disable=on cgroup_disable=pressure kasan.stacktrace=off kvm-arm.mode=protected msm.dpu_use_virtual_planes=1 bootconfig`
- `4.19` reference (`pipa_user_defconfig` / `kona.dtsi`): `rcupdate.rcu_expedited=1 rcu_nocbs=0-7 kpti=off ramoops_memreserve=4M`
- Built-in firmware search paths (`drivers/base/firmware_loader/main.c`): `/vendor/firmware`, `/vendor/firmware_mnt`, `/vendor/firmware_mnt/image` are searched automatically before `/lib/firmware`.
- **Note on Firmware Filenames (`.mbn` vs `.mdt`)**: `sm8250-xiaomi-pipa.dts` currently specifies `qcom/sm8250/xiaomi/pipa/*.mbn` (mainline/AOSP layout). If your untouched Android 17 `/vendor/firmware_mnt/image/` only contains split `.mdt`/`.bXX` images, update `firmware-name` in `sm8250-xiaomi-pipa.dts` to `"adsp.mdt"`, `"cdsp.mdt"`, `"slpi.mdt"`, `"venus.mdt"`, `"a650_zap.mdt"`.
- **Note on `RUST` / `ASHMEM` & `DEBUG_INFO_BTF`**: `CONFIG_RUST` / `CONFIG_ASHMEM` are disabled in `pipa_defconfig` because host `bindgen` is absent (Android 17 uses `memfd_create`). `CONFIG_MODVERSIONS`, `CONFIG_GENDWARFKSYMS`, and `CONFIG_DEBUG_INFO_BTF` are disabled for non-GKI compilation on hosts with `pahole < 1.26` / without `libdw-dev`.
- **Debugging / `pstore`**: `ramoops@b0000000` (`4 MiB`, aligned with `4.19` `msm_reserve_ramoops_memory`: `console-size=0x200000` at `0xb0000000`, `pmsg-size=0x200000` at `0xb0200000`, `record-size=0`, `ecc-size=0`) so logs remain readable in `4.19`'s `/sys/fs/pstore/console-ramoops-0` after reboot. Add `earlycon` or `androidboot.selinux=permissive` (test only, if debugging early userspace denials) on cmdline if needed.

## Hardware Test Log (2026-12-19, `pipa` `1d174109`, Slot `b`, RAM-only `fastboot boot`)
- **Device facts:** LineageOS `22.2-20261123-HOMEMADE-pipa` (Android 15), unlocked bootloader (`max-download-size: 805306368`), CSOT `0x42` panel (`msm_drm.dsi_display0=qcom,mdss_dsi_m82_42_02_0b_dual_dphy_video:`), `SKhynix HN8T15DEHKX075` UFS.
- **Fastboot quirk:** Xiaomi Pad 6 fastboot hangs if idle >15s; fire `fastboot boot` immediately upon fastboot enumeration.
- **Boot packaging finding:** Stock `boot_b` is **header v3** (no `dtb` slot; `vendor_boot_b` supplies the 4.19 `dtb`, `vendor_ramdisk`, and `cmdline`). For RAM-only testing without touching `vendor_boot_b`, pack a standalone **header v2** image (`57.5 MiB`):
  - `HEADER_VER=2`, `PAGESIZE=4096`, `kernel_addr=0x8000`, `ramdisk_addr=0x1000000`, `tags_addr=0x100`, `dtb_addr=0x1f00000`
  - Raw uncompressed ARM64 `Image` + concatenated gzip `vendor_ramdisk` + `boot_ramdisk` + `sm8250-xiaomi-pipa.dtb` (with `abl-ovf`) + `vendor_boot` `cmdline`.
- **Test progression (`pstore_logs/`):**
  1. `v3` appended `Image.gz-dtb`: ABL ignored appended DTB; `console-ramoops-0` still showed old `4.19`.
  2. `v2` (`abl-ovf`, old `ramoops` layout): `console-ramoops-0` vanished (6.18 overwrote `0xb0000000` with `record-size`/`ecc-size=16`).
  3. `v2` (`4.19`-aligned `ramoops`, `boot_backup` ramdisk only): full `57 KB` `6.18.39` log! Panicked at `0.374s` missing `first_stage_ramdisk/system/etc/fstab.qcom`.
  4. `v2` (combined `vendor_boot` + `boot_backup` ramdisks): `64 KB` log! UFS (6 LUNs) + PCIe came up; panicked at `1.579s` missing `/dev/block/by-name/super` (`soc@0` vs `soc`) and `msm-mdss` failed `-22` (UBWC missed `qcom,kona` after `dtbo_b` overwrote root `compatible`).
  5. `v2` (+ `of/base.c`, `of/platform.c`, `ubwc_config.c`): `160 KB` log, **81s runtime in Android 15 second-stage `init`!** Mounted `/metadata`, `/system`, `/system_ext`, `/product`, `/vendor`, `/odm`, `persist`, `firmware_mnt`, `dsp`, `bt_firmware`; bound `msm_dpu` + `DSI0/1` + `a650` (`drm` minor 1); probed `nt36523` SPI touch. Blocked in `post-fs-data` waiting on `/dev/qseecom` → `keymaster@4.0` → `keystore2` → `vold` (`/data` uses `wrappedkey_v0`).
  6. `v2` (`#8`, + `qseecom`, `qtee_shmbridge`, `legacy_ion` fd-return ABI, `pipa-ice`, `UFS_IOCTL_QUERY`, `CONFIG_CHR_DEV_SG`, `a600000.dwc3` UDC rename, SELinux kernel `READING_FIRMWARE` skip): **LIVE `adb shell` AND `adb logcat` ON `6.18.39`!** `/data` decrypted (`F2FS-fs (dm-38)`), `qseecomd`/`keymaster@4.0`/`keystore2`/`vold`/`adbd` all running.
     - Note: returning `0` for `ION_IOC_FREE` (`0xc0044901`) broke `libion.so` ABI detection (switched to handle ABI `0xc0204900`); reverted so it returns `-ENOTTY` (selects fd-return ABI `0xc0184900`).
     - Live `adb logcat` shows exactly 3 remaining Home Screen blockers: `/dev/ashmem` (`system_server`/`zygote`), `/dev/kgsl-3d0` (`SurfaceFlinger`), and `CONFIG_DRM_SIMPLEDRM` taking `/dev/dri/card0` (SELinux denial on `msm` `card1` in `vendor.qti.hardware.display.composer-service`).
  - Minor non-blocking issues noted: `arm-smmu` splash handover fault (`iova=0x9c4fde00`) on `clk_disable_unused` (`disp_cc_mdss_pclk1_clk`), `gpt-utils` SELinux denial reading `/dev/block/sdf`, `CamX` crash (Phase 2), `health-service.qti` missing `battery/capacity`, `rmt_storage` mmap, `earlyBootEnded` `-68`.

## Local Hardware Test Procedure (Do NOT Run Without Attached Device)
1. Verify device presence first:
   ```bash
   adb devices
   fastboot devices
   ```
2. Boot test image safely without touching `boot_a`, `dtbo_a`, or bootloader partitions (`xbl`, `abl`, `tz`, `aop`, `hyp`, `devcfg`, `uefisecapp`):
   ```bash
   # Repack test boot.img with Image.gz + DTB (or appended DTB) + existing ramdisk, then:
   fastboot boot out_boot/test_boot.img
   ```
3. Capture logs after boot or reboot:
   ```bash
   adb wait-for-device
   adb shell dmesg > dmesg.log
   adb shell ls -la /sys/fs/pstore/
   adb shell cat /sys/fs/pstore/console-ramoops-0 > console-ramoops.log
   ```
