# AGENT_HANDOFF.md — Xiaomi Pad 6 (`pipa`) ACK 6.18 Bring-Up

**Last Updated:** 2026-12-19

## Repository & Environment State
- **Target Repo:** `pipa_kernel_618/` (`https://github.com/paranoid-pipa/kernel_pipa-mainline.git`)
- **Branch / Base:** `6.18-pipa` at `ea1f87424301` (`Linux 6.18.39`, Android 17 ACK) — pushed to `origin/6.18-pipa`
- **Reference Trees Audited (Phase 1):**
  - `pipa_miui_kernel_618/` (`android17-6.18-lts`, Linux `6.18.68`, HEAD `519b80067`, base `268f9dcae`)
  - `pipa_kernel_7.2/` (PostmarketOS `linux-xiaomi-pipa` `7.2.4`, patches `0001`–`0018` + `config-xiaomi-pipa.aarch64`)
  - `pipa_miui_kernel_612/` (`main`, Linux `6.12.119`, HEAD `5db432f49`, base `650ac0021`)
  - `pipa_419_devicetrees/` & `pipa_kernel_419/` (ground-truth `pipa-sm8250-overlay.dts`, `pipa-sm8250.dtsi`, `xiaomi-sm8250-common.dtsi`, `kona.dtsi`, `pipa_user_defconfig`)
  - `pipa_419_data/` (Phase 2 reference only: Qualcomm rmnet/data path — skip unless needed for boot)
- **Toolchain:** ServerHive remote build via `../remote_build.sh` (`~/toolchain/clang-r614150/bin`, `Android clang 23.0.1`, `LLVM=1`, `ld.lld`). Note: `bazel/constants.scl` pins `CLANG_VERSION="r596125"` for Kleaf GKI builds; non-GKI `O=out` Kbuild uses `clang-r614150` per workspace policy.
- **Attached Hardware:** Xiaomi Pad 6 (`1d174109`, `23043RP34G`, CSOT `0x42` panel, SKhynix `HN8T15DEHKX075` UFS, active slot `_b`, unlocked bootloader). Current ROM: LineageOS `22.2-20261123-HOMEMADE-pipa` (Android 15, `4.19.246-N0-kernel+`, `boot_b` header v3).

## Verified Hardware Baseline (`pipa` / `sm8250`)
- **Board / SoC:** `xiaomi,pipa`, `qcom,sm8250` (`SM8250 v2.1`), `qcom,msm-id = <QCOM_ID_SM8250 0x20001>`, `qcom,board-id = <0x34 0>` (4.19 overlay uses `52 0` = `0x34 0`).
- **PMICs:** `pm8150` (USID `0x0`/`0x1`), `pm8150b` (USID `0x2`/`0x3`), `pm8150l` (USID `0x4`/`0x5`), plus `pm8009` (`0xa`/`0xb` used for camera rails in 4.19).
- **Key `reserved-memory` & `ramoops` (`4.19` + `7.2` + `6.18` verified):**
  - `xbl_aop_mem`: `0x80600000`, size `0x260000` (`no-map`)
  - `slpi_mem`: `0x88c00000`, size `0x2f00000` (`no-map`)
  - `adsp_mem`: `0x8bb00000`, size `0x2500000` (`no-map`)
  - `spss_mem`: `0x8e000000`, size `0x100000` (`no-map`)
  - `cdsp_secure_heap`: `0x8e100000`, size `0x4600000` (`no-map`)
  - `cont_splash_mem`: `0x9c000000`, size `0x2300000` (`no-map`) — matches `simple-framebuffer` `1800x2880` (`a8r8g8b8`)
  - `ramoops`: `0xb0000000`, size `0x400000` (`no-map`, `4 MiB`, followed by `disp_rdump` at `0xb0400000` in 4.19; `pmsg-size` + `console-size` + `record-size`, `ecc-size = <16>`)
- **Display & Backlight (M82 Dual-DSI TDDI LCD):**
  - Variants: Tianma (`0x36`, `xiaomi,pipa-tianma-nt36532`) and CSOT (`0x42`, `xiaomi,pipa-csot-nt36532`), `1800x2880@120Hz` (900x2880 per DSI link, 4 lanes each, DSC 1.1: `slice_height=20`, `slice_width=450`, `slice_count=2`, `dsc_slice_per_pkt=2`, `bpc=8`, `bpp=8`).
  - Rails: `vddio` (`vreg_l14a_1p88`), `dvddbuck` (TLMM 36, 1.3V — conflicts with `i2c13`!), `dvddldo` (TLMM 13, 1.3V), `enp` (TLMM 130, 5.5V), `enn` (TLMM 131, 5.5V). Reset: TLMM 75; TE: TLMM 66.
  - Backlight: `kinetic,ktz8866` on `&i2c11` (`0x11`), enable TLMM 139, 5 sinks. Android Light HAL expects `/sys/class/backlight/panel0-backlight` (and `max_brightness = 4095` on `pipa`).
  - Critical 6.18 DSI/DPU fixes discovered from `pipa_miui_kernel_618` & `7.2`:
    1. `dispcc-sm8250`: `CLK_DONT_HOLD_STATE` on DSI0/DSI1 `byte`/`pclk` clocks so orphan hold-state does not break PLL reset/lock.
    2. `dsi_manager.c`: honor `IS_MASTER_DSI_LINK(id)` / `DSI_0` master sync so bonded DSI commands are not dropped when `qcom,master-dsi` is on `mdss_dsi0`.
    3. `dsi_host.c` + `drm_mipi_dsi.h`: `dsc_slice_per_pkt` support (`= 2` for `nt36532`) and `dsi_get_pclk_rate()` (`167838720` Hz for 1800x2880 bonded DSC).
    4. `dsi_phy_7nm.c`: Xiaomi M82 ~1 GHz D-PHY timing table (`clk_zero=0x22`, etc.) required for HS lane lock; `dsi_phy.c` `ahb_clk` prepare/unprepare in runtime PM.
    5. `dpu_crtc.c` (`_dpu_crtc_get_pcc_coeff`): fix row-major vs column-major CTM transpose + `drm_color_ctm_s31_32_to_qm_n`; `dpu_6_0_sm8250.h`: `max_bw_high = 24000000`.
- **Touchscreen (TDDI SPI):**
  - Novatek `nt36523`/`nt36532` SPI driver on `&spi4` (TLMM 8/9/10, CS TLMM 11, IRQ TLMM 39 `0x2001`, `spi-max-frequency = 19200000`, `swrst-n8-addr = 0x03f0fe`), panel-coupled (`panel = <&display_panel>`), firmware `novatek/nt36532_csot.bin` or `novatek/nt36532_tianma.bin`.
- **Storage & Android Runtime:**
  - UFS (`ufs_mem_hc` + `ufs_mem_phy`), `dm-verity`, `erofs`, `f2fs`, `ext4`, `binder`/`hwbinder`/`vndbinder` + `binderfs`, `BPF_SYSCALL`/`CGROUP_BPF`/`BPF_LSM`, `ASHMEM` (or `memfd`; `CONFIG_ASHMEM` requires `CONFIG_RUST=y` in 6.18), `DMABUF_HEAPS` (`system` + CMA), firmware search paths `/vendor/firmware` & `/vendor/firmware_mnt`.

## Current Step & Next Actions
- **Completed (Phase 1 Kernel Port & Full Build Verified):**
  - Initial Phase 1 read-only audit of all 6 reference trees (`71ebe3a3896d`).
  - Subsystem 1 (`arm64: dts: qcom:`): `1d283ea3a2c1` (display, touch, rails, `ramoops`, OPP, Hall sensor) + `395080554b0d` (UFS ICE `crypto@1d90000`).
  - Subsystem 2 (`drm/msm:`, `drm/panel:`, `backlight:`): `c11dd20cedc8` (DSI `dsc_slice_per_pkt`, `IS_MASTER_DSI_LINK`, M82 D-PHY timings, PHY `ahb_clk` PM, DPU PCC CTM & `max_bw_high`), `20593cf27456` (`panel-novatek-nt36532.c`), `b185be4bdd40` (`ktz8866` `panel0-backlight` + 4095 HBM remap).
  - Subsystem 3 (`input: touchscreen:`): `78b4d83776fb` (`nt36523` / `nt36532` SPI driver with runtime panel maker firmware selection).
  - Subsystem 4 (`clk: qcom:`): `f780e01a1637` (`dispcc-sm8250` `CLK_DONT_HOLD_STATE` + `gcc-sm8250` `ufs_phy_gdsc` `RETAIN_FF_ENABLE`).
  - Subsystem 5 (`firmware_loader:`, `dma-buf: heaps:`): `be7e4b4308be` (`/vendor/firmware`, `/vendor/firmware_mnt`, `/vendor/firmware_mnt/image`), `b566563fb9a6` (`qcom,system` / `qcom,system-uncached` DMA-BUF heap aliases).
  - Subsystem 6 (`arm64: configs:`): `d0d032bcf1b1` + `20490f9e06f4` (non-GKI built-in `=y` `pipa_defconfig`).
  - **Build Result:** `Image.gz` (`16M`) and `sm8250-xiaomi-pipa.dtb` (`179K`, with `abl-ovf` + `4.19`-compatible `ramoops`) compiled cleanly with `clang-r614150` + `LLVM=1` (`LD=ld.lld`).
  - **Hardware Bring-Up Fixes (Verified on Device via RAM-only `fastboot boot`):**
    - `d3b9b9651cfb` (`arm64: dts: qcom:`): `sm8250-xiaomi-pipa-abl-ovf.dtsi` (149/149 `dtbo.img` fixups redirected to disabled nodes) + `ramoops@b0000000` aligned to `4.19` (`2 MiB` console + `2 MiB` pmsg, `record-size=0`, `ecc-size=0`).
    - `84c8956cd7e6` (`of:`): `of_machine_compatible_match()` `"xiaomi pipa"` model fallback (for `dtbo_b` overwriting root `compatible` to `qcom,kona*`) + root `soc@0` named `"soc"` for `androidboot.boot_devices=soc/1d84000.ufshc`.
    - `9b6be07ffc6c` (`soc: qcom: ubwc:`): match `qcom,kona` and `xiaomi,pipa` against `sm8250_data` (fixes `msm-mdss` probe error `-22`).
    - `9e37b97f8d74`–`ea1f87424301` (`dts`, `firmware: qcom`, `dma-buf: heaps`, `misc: qseecom`, `scsi: ufs`, `usb: gadget: udc`, `security: selinux`, `arm64: configs`): legacy QSEECom + SHMBridge + legacy ION fd-return ABI + wrapped-key ICE + `UFS_IOCTL_QUERY` + `a600000.dwc3` UDC rename + kernel `READING_FIRMWARE` SELinux skip.
  - **Push Status:** All commits pushed cleanly to `origin/6.18-pipa`.
- **Verified Hardware Boot Progress (2026-12-19, live `adb shell` / `logcat` on `6.18.39` `#8`):**
  - `6.18.39` boots cleanly into Android 15 userspace with live `adb shell` and `adb logcat` (`a600000.dwc3`, `adbd` running).
  - `/data` decrypted and mounted (`F2FS-fs (dm-38)`) via `pipa-ice` wrapped keys (`slot=0/1 ret=0`, `derive secret ret=0`).
  - `qseecomd`, `android.hardware.keymaster@4.0-service-qti`, `vendor.qti.hardware.qseecom@1.0-service`, `keystore2`, `vold`, `soter64`, `health-service.qti`, `sensors@1.0`, `vendor.lineage.health-service.default`, and `audio.service` are all running.
  - `/sys/class/backlight/panel0-backlight` (`ktz8866` on `i2c-11`) and `/sys/class/drm/{card1,card1-DSI-1,card1-Writeback-1,renderD128}` are registered.
  - **Remaining 3 Blockers to Home Screen (proven by live `adb logcat`):**
    1. `system_server` / `zygote` crash loop: `Failed to create ashmem: No such file or directory` (`ApplicationSharedMemory.nativeCreate`) — LineageOS 22.2 (Android 15) requires `/dev/ashmem`.
    2. `SurfaceFlinger` crash loop: `open(/dev/kgsl-3d0) failed: ENOENT` → `eglInitialize failed (EGL_BAD_ALLOC)` (untouched `/vendor` uses Adreno EGL).
    3. `vendor.qti.hardware.display.composer-service` `SIGSEGV` in `sdm::HWCSession::Init()`: `simpledrm` grabbed `/dev/dri/card0`, pushing `msm` to unlabeled `/dev/dri/card1` (`avc: denied { getattr } ... tcontext=u:object_r:device:s0`).
- **Next Up:**
  1. Provide `/dev/ashmem` (check C `ashmem.c` from `4.19` vs Rust `ashmem.rs` with `bindgen`).
  2. Disable `CONFIG_DRM_SIMPLEDRM` so `msm` display registers as `/dev/dri/card0`.
  3. Port KGSL (`drivers/gpu/msm/` + `sm8250-xiaomi-pipa-kgsl.dtsi`) while keeping `drm/msm` display (`DPU` + `DSI0/1` + `nt36532` + `ktz8866`) active on `/dev/dri/card0`.
  4. Re-test via RAM-only `fastboot boot` to reach `SurfaceFlinger`, lit display, touch, and Android Home Screen (`sys.boot_completed=1`).
  5. Investigate splash-handover `arm-smmu` fault (`iova=0x9c4fde00`) / `disp_cc_mdss_pclk1_clk` warning if display shows glitches once `SurfaceFlinger` starts.
  6. Once Phase 1 Home Screen is verified on device, move to Phase 2 (audio, WLAN/BT, camera, pen/keyboard, `pipa_419_data/`, deep suspend).
