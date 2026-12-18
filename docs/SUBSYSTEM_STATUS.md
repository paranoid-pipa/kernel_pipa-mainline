# Subsystem Status — `pipa_kernel_618` (Phase 1)

| # | Subsystem | Status | Commit Hash | Pushed | Notes / Blockers |
|---|---|---|---|---|---|
| 0 | Initial Phase 1 Audit & Handoff Docs | `in_progress` | Pending | No | Auditing complete; committing standalone `docs:` now |
| 1 | Devicetree (`arm64: dts: qcom:`) | `pending` | — | No | Upstream `sm8250-xiaomi-pipa.dts` exists; needs panel, touch, rails, OPP, ramoops |
| 2a | Display Panel (`drm/panel:`) | `pending` | — | No | Port `panel-novatek-nt36532.c` (`7.2` + `miui_618` fixes) |
| 2b | DRM/MSM DSI, PHY & DPU (`drm/msm:`) | `pending` | — | No | `dsc_slice_per_pkt`, master-DSI sync, M82 D-PHY timings, PCC transpose, `max_bw_high` |
| 2c | Backlight (`backlight:`) | `pending` | — | No | Audit `ktz8866.c` `panel0-backlight` & 4095 remap |
| 3 | Touchscreen (`input: touchscreen:`) | `pending` | — | No | Port `nt36523` SPI driver (`7.2` + `miui_618` 6.18 adaptations) |
| 4 | Clocks / UFS / SoC (`clk: qcom:`, `scsi: ufs:`) | `pending` | — | No | `dispcc-sm8250` `CLK_DONT_HOLD_STATE`; verify `ufs-qcom` & PMIC/regulators |
| 5 | Android / Firmware Shims | `pending` | — | No | `/vendor/firmware` & `/vendor/firmware_mnt` paths, binder/eBPF/SELinux/ashmem checks |
| 6 | Defconfig & Full Build (`arm64: configs:`) | `pending` | — | No | Non-GKI `pipa_defconfig` (`=y`) + `Image.gz` & `dtbs` verification |
