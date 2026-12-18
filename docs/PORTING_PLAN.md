# Phase 1 Porting Plan — `pipa_kernel_618` (AOSP Home Screen Bring-Up)

## Architecture Decision: Mainline-First Phase 1 vs Phase 2
- **Phase 1 target:** Non-GKI (`=y` built-in) `6.18` kernel booting AOSP Android 17 to Home Screen with untouched `/vendor`.
- **Display/GPU path:** Use upstream `drivers/gpu/drm/msm` (MDSS/DPU1 + Dual-DSI + 7nm PHY + Adreno A650/GMU) with `panel-novatek-nt36532` and `ktz8866` backlight, incorporating verified 6.18 fixes from `pipa_kernel_7.2` and `pipa_miui_kernel_618` (D-PHY timing, `dispcc` `CLK_DONT_HOLD_STATE`, DSI master sync, `dsc_slice_per_pkt`, DPU PCC transpose, `max_bw_high`). Defer `kgsl`/`qseecom`/CamX/audio/WLAN to Phase 2 unless AOSP `/vendor` explicitly probes for a Phase 1 shim.

## Atomic Commit Sequence

### 1. Devicetree (`arm64: dts: qcom:`)
- Cross-check existing `arch/arm64/boot/dts/qcom/sm8250-xiaomi-pipa.dts` against `pipa_419_devicetrees/`, `pipa_kernel_7.2/0001*`, and `pipa_miui_kernel_618/`.
- Verify `reserved-memory` (`xbl_aop_mem`, `slpi_mem`, `adsp_mem`, `spss_mem`, `cdsp_secure_heap`, `cont_splash_mem@9c000000`) and `ramoops@b0000000` (add `pmsg-size` and appropriate `record-size` within the `0x400000` region).
- Add panel regulators (`display_panel_dvdd_buck` TLMM 36, `display_panel_dvdd_ldo` TLMM 13), ensure `&i2c13` stays disabled (GPIO 36 conflict), add `&mdss`, `&mdss_dsi0` (master, dual-dsi, sync-dual-dsi), `&mdss_dsi1`, PHYs, reset/TE pinctrl (`gpio75`/`gpio66`), and `display_panel` node (plus CSOT/Tianma DTS split or compatible handling).
- Add `&spi4` + `touchscreen@0` (`novatek,NVT-ts-spi-nt36532` / `novatek,NVT-ts-spi`, IRQ TLMM 39, CS TLMM 11, panel phandle) and `SW_LID` (`tlmm 110`) / `SW_TABLET_MODE` (`tlmm 121`) if safe for Phase 1.
- Add `cpu7_opp_table` (`3187200000` Hz for SM8250-AC), `usb_1_dwc3` OTG/role-switch + Type-C connector ports, and verify `firmware-name` paths (`qcom/sm8250/xiaomi/pipa/...` vs `/vendor` layout) and `chosen`/Android `firmware/android` if needed.
- Compile check: `make O=out ARCH=arm64 LLVM=1 qcom/sm8250-xiaomi-pipa*.dtb`.

### 2. Display, DSI, Panel & Backlight (`drm/panel:`, `drm/msm:`, `backlight:`)
- `drm/panel:` Port `drivers/gpu/drm/panel/panel-novatek-nt36532.c` from `pipa_kernel_7.2/0006*` (and cross-check `pipa_miui_kernel_618` error-handling/regulator unwinding fixes; keep driver clean without verbose hex-dump spam). Update `Kconfig` and `Makefile`.
- `drm/msm:` Port:
  - `dsc_slice_per_pkt` in `include/drm/drm_mipi_dsi.h` and `drivers/gpu/drm/msm/dsi/dsi_host.c` (`7.2/0005*` + `pipa_miui_kernel_618` `dsi_get_pclk_rate()` check).
  - `IS_MASTER_DSI_LINK` sync trigger fix in `drivers/gpu/drm/msm/dsi/dsi_manager.c` (cleanly honoring DT `qcom,master-dsi` instead of hardcoded `DSI_1`).
  - M82 ~1 GHz D-PHY timing table in `drivers/gpu/drm/msm/dsi/phy/dsi_phy_7nm.c` and explicit `ahb_clk` prepare/unprepare in `dsi_phy.c` (`pipa_miui_kernel_618`).
  - DPU1 `max_bw_high = 24000000` in `dpu_6_0_sm8250.h` and `_dpu_crtc_get_pcc_coeff()` matrix transpose + `drm_color_ctm_s31_32_to_qm_n` fix in `dpu_crtc.c`.
- `backlight:` Check `drivers/video/backlight/ktz8866.c` for `"panel0-backlight"` name / 4095 HBM range remap on `xiaomi,pipa` so Android Light HAL controls brightness cleanly.

### 3. Touchscreen (`input: touchscreen:`)
- Port `drivers/input/touchscreen/nt36523/` from `pipa_kernel_7.2/0003*`, audited against `pipa_miui_kernel_618` for 6.18 API compatibility (`class_create`, `spi_driver.remove`, `of_match_table`, removing dead `pen_charge_state_notifier` externs if Phase 2 pen driver is not built, and clean `panel_follower` / firmware selection).

### 4. Clocks, Regulators, PMIC & UFS Storage (`clk: qcom:`, `scsi: ufs:`, etc.)
- `clk: qcom:` Add `CLK_DONT_HOLD_STATE` to DSI0/DSI1 link clocks in `drivers/clk/qcom/dispcc-sm8250.c` (`pipa_miui_kernel_618` `8e2c276e8`).
- `scsi: ufs:` Audit `ufs-qcom.c` / `ufshcd.c` / `phy-qcom-qmp-ufs.c` against `pipa_kernel_618` and `pipa_miui_kernel_618` (`phy_calibrate`, `qcom,disable-lpm`, inline crypto / wrapped key or standard ICE check).

### 5. Android & Firmware Compatibility Shims
- `firmware_loader:` Ensure default search paths include `/vendor/firmware`, `/vendor/firmware_mnt`, `/vendor/firmware_mnt/image` (or `firmware_class.path`) alongside `/lib/firmware`.
- Check `dpu_use_virtual_planes` default or cmdline `msm.dpu_use_virtual_planes=1` for SurfaceFlinger/HWC layer limits, `binder`/`binderfs`, `eBPF`, `SELinux`, `dm-verity`, `ASHMEM`/`memfd`.

### 6. Defconfig (`arm64: configs:`) & Full Build Verification
- Create clean non-GKI `arch/arm64/configs/pipa_defconfig` (derived from `gki_defconfig` / `defconfig` + SM8250 + Android + `pipa` built-in `=y` drivers, without debug/KASAN/KSU bloat unless needed).
- Full compile check of `Image.gz` and `dtbs` with `clang-r614150` + `LLVM=1`.
