# Subsystem Status — `pipa_kernel_618` (Phase 1)

| # | Subsystem | Status | Commit Hash | Pushed | Notes / Blockers |
|---|---|---|---|---|---|
| 0 | Initial Phase 1 Audit & Handoff Docs | `done` | `71ebe3a3896d`, `078a63937814` | No (auth) | Audited 6 trees; push pending GitHub auth |
| 1 | Devicetree (`arm64: dts: qcom:`) | `done` | `1d283ea3a2c1`, `395080554b0d` | No (auth) | `sm8250-xiaomi-pipa.dtb` compiled (`161K`) |
| 2a | Display Panel (`drm/panel:`) | `done` | `20593cf27456` | No (auth) | `panel-novatek-nt36532.c` built-in (`=y`) |
| 2b | DRM/MSM DSI, PHY & DPU (`drm/msm:`) | `done` | `c11dd20cedc8` | No (auth) | `dsc_slice_per_pkt`, `IS_MASTER_DSI_LINK`, M82 D-PHY, PCC/BW fixes |
| 2c | Backlight (`backlight:`) | `done` | `b185be4bdd40` | No (auth) | `ktz8866` `panel0-backlight` + 4095 HBM curve |
| 3 | Touchscreen (`input: touchscreen:`) | `done` | `78b4d83776fb` | No (auth) | `nt36523`/`nt36532` SPI driver built-in (`=y`) |
| 4 | Clocks / UFS (`clk: qcom:`) | `done` | `f780e01a1637` | No (auth) | `dispcc-sm8250` `CLK_DONT_HOLD_STATE`; `gcc-sm8250` `RETAIN_FF_ENABLE` |
| 5 | Android / Firmware & DMA-BUF Shims | `done` | `be7e4b4308be`, `b566563fb9a6` | No (auth) | `/vendor/firmware*` search paths; `qcom,system` heap aliases |
| 6 | Defconfig & Full Build (`arm64: configs:`) | `done` | `d0d032bcf1b1`, `20490f9e06f4` | No (auth) | `pipa_defconfig` (`=y`); `Image.gz` (`16M`) + `dtbs` built cleanly |
