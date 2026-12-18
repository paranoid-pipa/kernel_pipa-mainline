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
- **Output Artifacts (once compiled):**
  - `pipa_kernel_618/out/arch/arm64/boot/Image.gz`
  - `pipa_kernel_618/out/arch/arm64/boot/dts/qcom/sm8250-xiaomi-pipa*.dtb`

## Kernel Command Line & Bootconfig Notes
- `4.19` reference (`pipa_user_defconfig` / `kona.dtsi`): `rcupdate.rcu_expedited=1 rcu_nocbs=0-7 kpti=off ramoops_memreserve=4M`
- `miui_618` / `miui_612` reference (`pipa_defconfig`): `console=ttynull stack_depot_disable=on cgroup_disable=pressure kasan.stacktrace=off kvm-arm.mode=protected bootconfig`
- Recommended debug/bring-up cmdline additions when testing locally:
  - `firmware_class.path=/vendor/firmware,/vendor/firmware_mnt,/vendor/firmware_mnt/image` (also compiled into `fw_path[]` once firmware shim is added)
  - `msm.dpu_use_virtual_planes=1` (if virtual planes are not defaulted to `true` in `dpu_kms.c`)
  - `earlycon` / `pstore` (`ramoops` at `0xb0000000`, `4 MiB` total)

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
