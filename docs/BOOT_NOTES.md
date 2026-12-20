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
  7. `v10`–`v12` (+ C `ashmem`, `DRM_MSM_DISPLAY_ONLY`, Adreno 650 KGSL skipping `0x50e` protected perfctr clear, `dpu_sde_compat` connector `sde_drm_roi_v1` & UBWC `/5/1` formats): `BootAnimation` rendered cleanly on Adreno 650 (`sf_v11.png`), dual-pipe `RGBX_8888_UBWC` SDE composition active (`Pipe-1` `71` + `Pipe-2` `65`), zero KGSL faults.
  8. `v13`–`v16` (+ `pipa_battery_shim` with `/sys/class/qcom-battery/input_suspend` matching vendor `genfscon` `vendor_sysfs_battery_supply`): **`sys.boot_completed=1`, `bootanim=stopped`, `com.android.launcher3/.uioverrides.QuickstepLauncher` running (`sf_v16.png` `6.9 MB`), `IChargingControl/default` & `IFastCharge/default` registered with zero SELinux denials!** `pstore_v14..v16` proved 120.00 Hz HW vblank (`8.33 ms`), `maker=0x42`, `pwr=0x9e`, `sig=0x80`, `err=0x0`, `mux=0xc0`, `en=0x5f brt=1328 flag=0x0`, `dsc_mask=0x3`.
  9. `v17`–`v18` (solid-WHITE LM border-color bisect lit up the glass immediately → isolated plane alpha!): Fixed `dpu_crtc.c` handling of 8-bit (`0..255`) `"alpha"` from untouched `4.19` `libsdedrm.so` (`255 >> 8 == 0` made every frame transparent!). **BootAnimation and Android 15 Home Screen visible live on the Xiaomi Pad 6 LCD!**
  10. `v19` (+ stock PM8150B `c440000.qcom,spmi/.../qcom,qpnp-smb5` sysfs hierarchy in `pipa_battery_shim`, reverted all temp debug traces): **`dumpsys battery` reports `present: true`, `level: 80`, `Discharging`, `Good`, `4000 mV`, `25.0°C`, `Li-poly`, `8840000` uAh** with zero SELinux denials.
  11. `v20`–`v22` (+ built-in `novatek_nt36532_m82_fw_{csot,tm}.bin` from `4.19` ihex, `POINT_DATA_LEN=108` fixing `UBSAN` panic at `point_data[99]` in `nvt_ts_work_func`, point/pen checksums, `9.6 MHz` SPI4 + `drive-strength = <6>`, `dpu_sde_compat` `input_fence`/`blend_op`/`output_fence`): **Touch firmware loads in `105 ms` (`fw_ver=0x12`, `PID=5975`) and touch input works** without panicking.
- **Known remaining polish issues (tested on `v22`):**
  1. Touch input is jittery/glitchy (needs live `getevent -lt` dump to distinguish finger vs ghost pen vs `input_x`/`input_y` parsing or SPI timing).
  2. Display flickers on UI input/animations (wiring `input_fence` triggered `-EBUSY` drops in SDM; flicker still present).
  3. Locking the screen goes black without fully killing the panel/backlight glow (`ktz8866` holds `vddpos`/`vddneg` enabled permanently).
- **Phase 2 reference repos recorded:** `pipa_419_audio/`, `pipa_419_wlan/`, `pipa_419_data/` (Qualcomm rmnet/data path — deferred).
- Minor non-blocking issues noted: `arm-smmu` splash handover fault (`iova=0x9c4fde00`), `gpt-utils` SELinux denial on `/dev/block/sdf`, `CamX` crash loop (Phase 2), `rmt_storage` mmap, `earlyBootEnded` `-68`.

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
