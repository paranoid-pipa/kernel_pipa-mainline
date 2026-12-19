# Subsystem Status — `pipa_kernel_618` (Phase 1)

| # | Subsystem | Status | Commit Hash | Pushed | Notes / Blockers |
|---|---|---|---|---|---|
| 0 | Initial Phase 1 Audit & Handoff Docs | `done` | `71ebe3a3896d`, `078a63937814` | Yes | Audited reference trees (`pipa_419_data/` added as Phase 2 ref) |
| 1 | Devicetree (`arm64: dts: qcom:`) | `done` | `1d283ea3a2c1`, `395080554b0d`, `d3b9b9651cfb` | Yes | `abl-ovf` 149/149 fixups + `4.19`-compatible `ramoops@b0000000` (`179K` DTB) |
| 2a | Display Panel (`drm/panel:`) | `done` | `20593cf27456` | Yes | `panel-novatek-nt36532.c` built-in (`=y`) |
| 2b | DRM/MSM DSI, PHY & DPU (`drm/msm:`) | `done` | `c11dd20cedc8` | Yes | Bound on hardware (`msm 1.13.0`, DPU rev `0x60000000`, minor 1) |
| 2c | Backlight (`backlight:`) | `done` | `b185be4bdd40` | Yes | `ktz8866` `panel0-backlight` + 4095 HBM curve |
| 3 | Touchscreen (`input: touchscreen:`) | `done` | `78b4d83776fb` | Yes | Probed on hardware; waiting on panel power-on |
| 4 | Clocks / UFS (`clk: qcom:`) | `done` | `f780e01a1637` | Yes | UFS `HN8T15DEHKX075` (6 LUNs) + `/metadata` + `dm-0..4` mounted |
| 5 | Android / Firmware, OF, UBWC & DMA-BUF Shims | `done` | `be7e4b4308be`, `b566563fb9a6`, `84c8956cd7e6`, `9b6be07ffc6c` | Yes | `/vendor/firmware*`, `soc` bus name, `xiaomi pipa` compat fallback, UBWC `qcom,kona` |
| 6 | Defconfig & Full Build (`arm64: configs:`) | `done` | `d0d032bcf1b1`, `20490f9e06f4`, `ea1f87424301` | Yes | `pipa_defconfig` (`=y`); `Image.gz` (`16M`) + `dtbs` built cleanly |
| 7 | QSEECOM / SHMBridge / Legacy ION / Wrapped-Key ICE / USB UDC | `done` | `9e37b97f8d74`–`113015778d9e` | Yes | Live-verified: `/data` decrypted, `qseecomd`/`keymaster`/`keystore2`/`adbd` up |
| 8 | `/dev/ashmem` | `next` | — | — | Required by Android 15 `system_server`/`zygote` (`ApplicationSharedMemory`) |
| 9 | Display `card0` (`DRM_SIMPLEDRM=n`) | `next` | — | — | `simpledrm` took `card0`, causing SELinux denial on `msm` `card1` in SDM HWC |
| 10 | Adreno KGSL (`drivers/gpu/msm/`) | `next` | — | — | Untouched `/vendor` EGL needs `/dev/kgsl-3d0` (keep `drm/msm` display active) |
