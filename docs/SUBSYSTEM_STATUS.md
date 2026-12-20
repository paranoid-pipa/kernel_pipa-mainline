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
| 8 | `/dev/ashmem` (`staging: android:`) | `done` | `8b482d1313cd` | Yes | C port (`ashmem_c.c`) live-verified for Android 15 `system_server`/`zygote` |
| 9 | Display `card0` & SDE compat (`drm/msm:`) | `done` | `a370d08ca7fc` | Yes | `DRM_MSM_DISPLAY_ONLY`, UBWC `/5/1`, `sde_drm_roi_v1`, 8-bit `alpha`, `input_fence`/`blend_op`/`output_fence` live-verified (Home Screen visible @ 120 Hz; polish: input flicker) |
| 10 | Adreno 650 KGSL (`gpu: kgsl:` + DTS/SMMU/SCM) | `done` | `d9568593580a`, `cbc0cf95a6ca`, `e523c995de1d`, `75ff6ea48c37` | Yes | Renders real 1800×2880 BootAnimation & Home Screen with zero GPU faults (`0x50e` perfctr clear skipped) |
| 11 | Battery & Health Shim (`power: supply:`) | `done` | `567ff3c8bbe1` | Yes | Static `80%` battery under stock PM8150B `vendor_sysfs_battery_supply` path + `/sys/class/qcom-battery/input_suspend` (`IChargingControl/default` registered, zero SELinux denials) |
| 12 | Built-in Touch Firmware & `nt36532` (`firmware:`, `input: touchscreen:`) | `done` | `c90e93e7cd12`, `7a6196279578` | Yes | `novatek_nt36532_m82_fw_{csot,tm}.bin` embedded (`105 ms` FW load, `PID=5975`), `POINT_DATA_LEN=108` + checksums (touch works; polish: jitter/glitches) |
| 13 | Defconfig (`arm64: configs:`) | `done` | `77be257b3ccc` | Yes | Updated `pipa_defconfig` (`DRM_SIMPLEDRM=n`, `DRM_MSM_DISPLAY_ONLY=y`, `ASHMEM=y`, `QCOM_KGSL=y`, `BATTERY_PIPA_SHIM=y`, `EXTRA_FIRMWARE`) |

## Known Remaining Phase 1 Polish Bugs
1. **Touch jitter/glitches:** `nt36532` responds after `POINT_DATA_LEN=108` + built-in firmware, but remains jittery/glitchy even at `9.6 MHz` SPI with point/pen checksums (needs live `getevent -lt` capture).
2. **Input flicker:** Screen flickers during UI animations/input; `v22` wired `input_fence` (`sync_file_get_fence`) and logged `-EBUSY` commits in SDM, flicker still present (needs `hwVsync`/present-fence investigation).
3. **Screen lock glow:** Locking turns pixels black without fully shutting off the LCD bias/backlight glow (`ktz8866` holds `vddpos`/`vddneg` enabled via `devm_regulator_get_enable`).
