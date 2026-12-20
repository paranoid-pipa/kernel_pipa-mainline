# AGENT_HANDOFF.md — Xiaomi Pad 6 (`pipa`) ACK 6.18 Bring-Up

**Last Updated:** 2026-12-20

## Repository & Environment State
- **Target Repo:** `pipa_kernel_618/` (`https://github.com/paranoid-pipa/kernel_pipa-mainline.git`)
- **Branch / Base:** `6.18-r4` at `a6bf7e8b175e` (`Linux 6.18.39`, Android 17 ACK) — plus this `docs:` commit, pushed to `origin/6.18-r4` (previous `origin/6.18-pipa` untouched at `3d1e9c071e3e`)
- **Reference Trees Audited (Phase 1):**
  - `pipa_miui_kernel_618/` (`android17-6.18-lts`, Linux `6.18.68`, HEAD `519b80067`, base `268f9dcae`)
  - `pipa_kernel_7.2/` (PostmarketOS `linux-xiaomi-pipa` `7.2.4`, patches `0001`–`0018` + `config-xiaomi-pipa.aarch64`)
  - `pipa_miui_kernel_612/` (`main`, Linux `6.12.119`, HEAD `5db432f49`, base `650ac0021`)
  - `pipa_419_devicetrees/` & `pipa_kernel_419/` (ground-truth `pipa-sm8250-overlay.dts`, `pipa-sm8250.dtsi`, `xiaomi-sm8250-common.dtsi`, `kona.dtsi`, `pipa_user_defconfig`)
  - `pipa_419_data/` (Phase 2 reference only: Qualcomm rmnet/data path — skip unless needed for boot)
- **Toolchain:** ServerHive remote build (`curiousnom@waffle.serverhive.in:22`, `Host ServerHive` in `~/.ssh/config`, repo at `~/pipa_kernel_618`, `-j$(nproc --all)`, `~/toolchain/clang-r614150/bin`, `LLVM=1`, `LD=ld.lld`). Note: `bazel/constants.scl` pins `CLANG_VERSION="r596125"` for Kleaf GKI builds; non-GKI `O=out` Kbuild uses `clang-r614150` per workspace policy.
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
  - **Phase 1 Home Screen Milestone Reached (`v18`–`v22`, verified on `1d174109` via RAM-only `fastboot boot`):**
    - `8b482d1313cd` (`staging: android:`): C ashmem driver for legacy `/dev/ashmem`.
    - `d9568593580a` (`arm64: dts: qcom: pipa:`): KGSL node and aligned touch SPI4 config (`9.6 MHz`, `drive-strength = <6>`, `bias-disable`).
    - `cbc0cf95a6ca` (`iommu/arm-smmu-qcom:`): export Adreno hooks for KGSL integration.
    - `e523c995de1d` (`firmware: qcom:`): expose SCM helpers required by KGSL.
    - `75ff6ea48c37` (`gpu: kgsl:`): port Adreno 650 KGSL and skip `0x50e` protected perfctr clear.
    - `a370d08ca7fc` (`drm/msm:`): display-only mode and SDE compat layer for `pipa` (fixes 8-bit `alpha` transparency where `255 >> 8 = 0` hid all frames).
    - `7a6196279578` (`input: touchscreen: nt36523:`): fix `nt36532` `POINT_DATA_LEN=108` and point/pen checksums.
    - `567ff3c8bbe1` (`power: supply:`): minimal Phase 1 `pipa` battery shim matching stock `/sys/class/qcom-battery/input_suspend` and PM8150B parent path (zero SELinux denials, `80%` battery).
    - `c90e93e7cd12` (`firmware:`): built-in Novatek `nt36532` CSOT/Tianma touch firmware (`CONFIG_EXTRA_FIRMWARE`, loads in `105 ms`).
    - `77be257b3ccc` (`arm64: configs: pipa:`): enable KGSL, display-only MSM, ashmem, battery shim, and built-in touch firmware.
  - **Push Status:** All commits pushed cleanly to `origin/6.18-pipa`.
- **Verified Hardware Boot Progress (2026-12-20, live `test_618_boot_v22.img` on `1d174109`):**
  - **Android 15 Home Screen reached (`sys.boot_completed=1`, `bootanim=stopped`)** with untouched `/vendor` (`com.android.launcher3/.uioverrides.QuickstepLauncher`, `com.android.systemui`).
  - Adreno 650 KGSL rendering cleanly with zero GPU faults.
  - Dual-pipe UBWC SDE display (`Pipe-1` `71` + `Pipe-2` `65`) running at `120.00 Hz` HW vblank (`8.33 ms`, commits in `6-7 ms`) with `nt36532` CSOT panel + `ktz8866` backlight.
  - `vendor.lineage.health-service.default` (`IChargingControl/default`, `IFastCharge/default`) and `android.hardware.health-service.qti` working (`dumpsys battery`: `present: true`, `level: 80`, `Discharging`, `Good`, `4000 mV`, `25.0C`) with zero SELinux denials.
  - Novatek `nt36532` SPI touchscreen firmware loads cleanly and responds without panicking; GPIO keys (`KEY_POWER`, `KEY_VOLUMEUP`, `KEY_VOLUMEDOWN`, `SW_LID`) work.
  - All temporary display/DPU/DSI/KGSL debug traces were reverted cleanly before `v19`–`v22`.
- **Latest Fixes Pushed on `6.18-r4` (`v23`–`v27`, live-verified on `test_618_boot_v27.img`):**
  - `5ae345396024` (`arm64: dts: qcom: pipa:`): removed duplicate `&qup_spi4_cs_gpio` / `&qup_spi4_data_clk` overrides.
  - `dfce0193410a` (`drm/msm:`): serialized `DRM_MODE_ATOMIC_NONBLOCK` commits (`nonblock = false`) on `xiaomi,pipa` under `CONFIG_DRM_MSM_DISPLAY_ONLY` to eliminate SDM `-EBUSY` stalls and `PowerOff` `NullCommit` failure.
  - `d361a13466e3` (`backlight: ktz8866:`): registered `panel0-backlight` under `soc/ae00000.qcom,mdss_mdp` with `1000:1000` (`0664`) sysfs ownership and tracked `vddpos`/`vddneg` refcounts released on blank (screen turns fully off on lock, verified on `v23`).
  - `4228b8379dc2` (`gpu: kgsl:`): fixed inverted `PAGE_MASK`/`~PAGE_MASK` math and `for_each_sg_page()` `orig_nents` bound in `kgsl_cache_range_op()`.
  - `a6bf7e8b175e` (`gpu: kgsl:`): normalized legacy total-array `cmdsize`/`objsize`/`syncsize` from untouched 4.19 `/vendor/lib64/libgsl.so` (`V@0530.55.1`) and propagated `copy_struct_from_user()` errors in `kgsl_drawobj.c`. **Verified live on `v27`:** zero `Adreno-GSL` errors and intact text glyphs + Clock hands across Home, app drawer, scrolled drawer, and light/dark shade on both `skiagl` and `skiavk`.
- **Known Remaining Phase 1 Polish Bugs (to re-verify on `v27`):**
  1. **Touch jitter/glitches:** raw `event3` capture on `v22` was smooth at `120.00 Hz`, but user still reported buggy touch after wake on `v23` (capture live `event3`/`event4` + `dumpsys input` after lock/wake on `v27`).
  2. **Display flicker:** `dfce0193410a` serializes `NONBLOCK` commits; verify smoothness and `hwVsync`/`output_fence` on `v27`.
  3. **Screen-lock glow:** `d361a13466e3` turned screen off on lock in `v23`; verify lock/wake stability on `v27`.
- **Next Up:**
  1. Re-verify touch (post-wake `event3`/`event4`), animation smoothness/flicker, and lock/wake cycle on `v27`.
  2. Clean up minor non-blocking `pipa-kgsl: preemption` info logs in `drivers/gpu/msm/adreno_a6xx_ringbuffer.c` and consider addressing `scripts/sorttable.c:452` `-Wunused-but-set-global` under `clang-r614150`.
  3. Once Phase 1 polish is complete, move to Phase 2 (audio, WLAN/BT, camera, pen/keyboard, `pipa_419_data/`, deep suspend).
