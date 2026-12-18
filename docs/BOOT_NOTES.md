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
- **Debugging / `pstore`**: `ramoops@b0000000` (`4 MiB`: `record-size=0x100000`, `console-size=0x200000`, `pmsg-size=0x100000`, `max-reason=4`). Add `earlycon` or `androidboot.selinux=permissive` (test only, if debugging early userspace denials) on cmdline if needed.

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
