# AGENTS.md — Xiaomi Pad 6 (`pipa`) ACK 6.18 Bring-Up Rules

**First action on startup:** Read `AGENT_HANDOFF.md` and `docs/` (`PORTING_PLAN.md`, `SUBSYSTEM_STATUS.md`, `BOOT_NOTES.md`) before touching any code, and resume from the next unfinished step without re-auditing completed subsystems.

## Core Bring-Up Scope & Constraints
- **Target:** Minimum viable AOSP boot to the Android Home Screen (Launcher) on `pipa_kernel_618/` (`sm8250` / Snapdragon 870) as a **non-GKI (built-in `=y`)** kernel.
- **Untouched `/vendor`:** Never modify `/vendor`. Keep all compatibility fixes in the kernel or test `boot.img` ramdisk.
- **Phase 1 vs Phase 2:**
  - Phase 1 (in scope): SoC core, clocks, RPMh, regulators, SPMI/PMIC, `reserved-memory`/`ramoops`, UFS + DMA-BUF heaps + f2fs/ext4/erofs + dm-verity/AVB, upstream DRM/MSM (`msm`) + MDSS/DPU + DSI + `nt36532` panel + `ktz8866` backlight + Adreno 650 (`a650` + GMU), Novatek SPI touchscreen + GPIO keys, Binder/eBPF/SELinux/ashmem/memfd, firmware search paths.
  - Phase 2 (deferred): Camera, audio/SoundWire (`pipa_419_audio/`), Wi-Fi/BT (`pipa_419_wlan/`), sensors, NFC, haptics, pen/keyboard accessories, deep suspend tuning, and downstream-only parity (`kgsl`, `qseecom`, CamX) if needed later.

## Reference Verification Rule
- Cross-reference `../pipa_miui_kernel_618/`, `../pipa_kernel_7.2/`, `../pipa_miui_kernel_612/`, `../pipa_kernel_419/`, and `../pipa_419_devicetrees/` before implementing each subsystem.
- Treat `../pipa_miui_kernel_618/` strictly as a **reference, never as truth**: verify every diff against `4.19` hardware specs and `7.2` mainline cleanliness, drop hacks/dead code/debug spam, and re-author clean minimal changes.

## Toolchain & Environment-Adaptive Build/Test
- **Toolchain:** Prepend `~/toolchain/clang-r614150/bin` (or `$PWD/../toolchain/clang-r614150/bin`) to `PATH` and build with `ARCH=arm64 LLVM=1 LD=ld.lld` (use `CC="ccache clang"` if `ccache` is available). Only switch revisions in `~/toolchain/` if `clang-r614150` hits a toolchain bug or build constants require it.
- **Build:** If `../remote_build.sh` exists, use it; otherwise build locally inside `pipa_kernel_618/` with persistent `O=out`:
  ```bash
  PATH="$HOME/toolchain/clang-r614150/bin:$PATH" KBUILD_BUILD_TIMESTAMP='' \
    make -j"$(nproc)" O=out ARCH=arm64 LLVM=1 CC="ccache clang" LD=ld.lld Image.gz dtbs
  ```
  Never run `make clean` or `make mrproper` unless Kbuild reports corrupted dependencies.
- **Hardware Testing:** Always check `adb devices` / `fastboot devices` first. If no device is attached, do NOT block or fail — compile cleanly, commit/push, and update `docs/BOOT_NOTES.md`. When testing on hardware, use `fastboot boot` (or inactive Slot B); never flash `boot_a`, `dtbo_a`, or bootloader partitions (`xbl`, `abl`, `tz`, `aop`, `hyp`, `devcfg`, `uefisecapp`).

## Git Commit, Push & Rebase-Clean Docs Policy
- **Atomic subsystem commits:** Never bundle unrelated subsystems or docs together. Stage, compile-check, commit, and `git push` each subsystem separately:
  1. `arm64: dts: qcom:` & `dt-bindings:`
  2. `drm/panel:` / `drm/msm:` / `backlight:`
  3. `input: touchscreen:`
  4. `clk:` / `scsi: ufs:` / `regulator:` / SoC drivers (one commit per subsystem)
  5. Android/firmware shims
  6. `arm64: configs:`
- **Standalone `docs:` commits:** Always commit and `git push` `AGENTS.md`, `AGENT_HANDOFF.md`, and `docs/` in their own `docs: ...` commits so all documentation commits can be dropped cleanly via `git rebase -i` later.
- **LineageOS commit style:** `<subsystem>: <lowercase imperative summary>` (no trailing period), 72-char wrapped body explaining *what*, *why*, provenance, and 6.18 adaptations, plus `Signed-off-by: CuriousNom <aryanbiswas7585@gmail.com>`.
- **Hygiene:** Keep temporary logs/scripts untracked or in `.git/info/exclude`.
