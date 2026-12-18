# AGENT_HANDOFF.md — Xiaomi Pad 6 (`pipa`) ACK 6.18 Bring-Up

**Last Updated:** 2026-12-18

## Repository & Environment State
- **Target Repo:** `pipa_kernel_618/` (`https://github.com/paranoid-pipa/kernel_pipa-mainline.git`)
- **Branch / Base:** `6.18-pipa` at `3dd93d5f1d92` (`Linux 6.18.39`, Android 17 ACK)
- **Reference Trees Audited (Phase 1):**
  - `pipa_miui_kernel_618/` (`android17-6.18-lts`, Linux `6.18.68`, HEAD `5d7d2875f`, base `268f9dcae`)
  - `pipa_kernel_7.2/` (PostmarketOS `linux-xiaomi-pipa` `7.2.4`, patches `0001`–`0018` + `config-xiaomi-pipa.aarch64`)
  - `pipa_miui_kernel_612/` (`main`, Linux `6.12.119`, HEAD `5db432f49`, base `650ac0021`)
  - `pipa_419_devicetrees/` & `pipa_kernel_419/` (ground-truth `pipa-sm8250-overlay.dts`, `pipa-sm8250.dtsi`, `xiaomi-sm8250-common.dtsi`, `kona.dtsi`, `pipa_user_defconfig`)
- **Toolchain:** `~/toolchain/clang-r614150/bin` (`Android clang 23.0.1`, `LLVM=1`, `ld.lld`). Note: `bazel/constants.scl` pins `CLANG_VERSION="r596125"` for Kleaf GKI builds; local non-GKI `O=out` Kbuild uses `clang-r614150` per workspace policy. `ccache` (`/usr/bin/ccache`), `rustc` (`/usr/bin/rustc`), and `pahole` (`/usr/bin/pahole`) are installed.
- **Attached Hardware:** None (`adb devices` empty — headless server mode; compile-verify and push commits, log test commands in `docs/BOOT_NOTES.md`).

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
- **Completed:**
  - Initial Phase 1 read-only audit of all 6 reference trees (`71ebe3a3896d`).
  - Subsystem 1 (`arm64: dts: qcom:`): Updated `sm8250-xiaomi-pipa.dts` and verified clean `sm8250-xiaomi-pipa.dtb` build with `clang-r614150` + `LLVM=1` (`1d283ea3a2c1`).
  - Note: `git push` requires GitHub HTTPS credentials in this non-interactive environment; commits are cleanly stacked locally on `6.18-pipa` ready to push.
- **Next Up:**
  1. Subsystem 2 (`drm/panel:`, `drm/msm:`, `backlight:`): Port `panel-novatek-nt36532`, DSI `dsc_slice_per_pkt` + master-DSI sync + M82 D-PHY timings + DPU PCC/BW fixes, and `ktz8866` `panel0-backlight` adaptation.
  2. Subsystem 3 (`input: touchscreen:`): Port `nt36523` SPI touchscreen driver.
  3. Subsystem 4 (`clk: qcom:`, `scsi: ufs:`): `dispcc-sm8250` `CLK_DONT_HOLD_STATE`, verify UFS/QMP PHY.
  4. Subsystem 5 (Android / Firmware shims) & Subsystem 6 (`pipa_defconfig` + full `Image.gz dtbs` build).
