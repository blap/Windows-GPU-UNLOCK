# Changes

## Unreleased — GB206 (RTX 5060 Ti) read-only diagnostic target and 5060ti benchmark

- Add `GU_GB206_2D04`, a strictly read-only UEFI preflight target for the RTX 5060
  Ti 16GB (`10de:2d04`, subsystem `1462:5351`, MSI). Blackwell has no unlock path
  (upstream marks the family "Not supported"; encrypted RISC-V boot), so every
  experimental/write-test define is rejected at compile time and the binary can
  never arm. New shared macros `GU_DIAG_TARGET`/`GU_DIAG_CAPTURE`/`GU_DIAG_PREFIX`
  reuse the GA107 capture structure without changing GA107 output.
- Blackwell safety limits: the MMIO allowlist is only PMC BOOT_0/1 (`0x0`/`0x4`);
  Ampere selector/GFW/WPR2/layout offsets are never read and `LayoutEstimate` is
  excluded. ColdCheck reads only the two PMC straps via `GuRead32Optional` and
  returns `EFI_NOT_READY`. The 1 MiB PROM window at `BAR0+0x300000` is unverified
  on Blackwell and is skipped by default; `-BlackwellPromCapture`
  (`GU_GB206_PROM_CAPTURE`) opts in to a hash-only capture with no pinned hash.
  BAR0 discovery accepts a full 16 GiB Resizable BAR aperture above 4 GiB.
- `build.ps1 -Gpu GB206-2D04` emits `build/gb206/RTX5060TI-PREFLIGHT.EFI`
  (`Mode=gb206-diagnostic-preflight-only`, `CanArm=false`, `HardwareTested=false`).
  `test-all.ps1 -Gpu GB206-2D04` runs the new `tests/test_gb206_preflight.c` host
  suite: synthetic GB206 config/BAR/GOP, zero writes/DMA/FLR/ownership, PMC-only
  MMIO contract, PROM skip, identity/subsystem/capability-chain rejection, ReBAR
  aperture, empty firmware tables and unreadable-strap refusal. GA107 and RTX3090
  suites remain green. The GB206 preflight has never run on real silicon.
- Add `benchmark/compute-benchmark-5060ti.cu` and `-Card 5060ti` to
  `build.ps1`/`run-benchmark.ps1`/`test-runner.ps1`, and register
  `NVIDIA GeForce RTX 5060 Ti` in `compare_results.py`. Blackwell requires
  `sm_120`, so the 5060ti build refuses the pinned CUDA 12.6 packages and needs an
  external CUDA 13.x toolkit (`-CudaRoot`/`CUDA_PATH`). The default `-VcVars` now
  points at VS 18 Community.
- Built the 5060ti binary with CUDA 13.5 (cuBLAS 13.10) and VS18, then measured a
  stock baseline on the real RTX 5060 Ti (driver 621.01): medians of three trials
  were 18.87 TFLOPS FP32, 50.25 FP16, 50.09 BF16 and 25.96 TF32
  (`benchmark/results/20261114-173222-353`). Current-state measurement only; no
  unlock ran or is possible on this Blackwell card.
- See `gb206-preflight/README.md` (PT) for the USB boot procedure, risks and the
  online references (upstream FAQ/issue #83; Windows port issue #274, whose
  missing pre-boot data this capture supplies).

## Unreleased — RTX 3050 6GB Laptop benchmark target and external CUDA mode

- Add `benchmark/compute-benchmark-3050.cu` and `-Card 3050` to
  `build.ps1`/`run-benchmark.ps1`, and register
  `NVIDIA GeForce RTX 3050 6GB Laptop GPU` in `compare_results.py`. The binary
  keeps the four-mode 4096/30-sample/two-second protocol and requires the exact
  model at `0000:01:00.0`.
- Accept `power.limit=[N/A]` only for the 3050. Maximum SM and memory clock
  settings stay mandatory, and every other model still needs a numeric power
  limit; the runner and comparison context keep recording all three values.
- Add external-toolkit mode to `build.ps1` (`-CudaRoot` or `CUDA_PATH`) for
  machines without `benchmark/packages/`. It records the real CUDA/cuBLAS
  versions in `runtime-verification.json`, and `run-benchmark.ps1` validates the
  metadata check and every trial against that record instead of hardcoded 12.6
  values. Pinned-packages mode still requires CUDA 12.6 / cuBLAS 12.6.0.
- Extend the host tests: `test_compare_results.py` covers the laptop fixture,
  the scoped `[N/A]` power rule and the per-model executable (31 tests);
  `test-runner.ps1` runs all 20 synthetic scenarios for each of the four cards.
- Built the 3050 binary with CUDA 13.5 and VS18, then measured a stock baseline
  on the real card (driver 621.01): medians of three trials were 5.67 TFLOPS
  FP32, 18.06 FP16, 19.23 BF16 and 9.80 TF32. This is a current-state
  measurement only; no unlock ran on this machine and no speedup is implied.

## Unreleased — opt-in GA107 experimental write profile (hardware untested)

- Add `GU_EXPERIMENTAL_GA107`, an opt-in compile-time target for the RTX 3050
  6GB Laptop (`10de:25ec`, subsystem `17aa:3d06`). The default GA107 build
  still selects `GU_PREFLIGHT_ONLY` and has no write path; experimental GPU
  defines, host write tests, fixed stock selectors and `-ExperimentalUnlock`
  remain rejected for GA107 unless the explicit switch is used. The new switch
  requires `-Gpu GA107-25EC`, an `entryLatchedSs1*` policy and no other
  experimental profile.
- Provide two entry-latched policies because this board's `SS0`/`SS1` differ
  between boots: `entryLatchedSs1Preserve` writes only the `SS0=0x88888888`
  target, and `entryLatchedSs1Full` performs one guarded `SS1=0x8` write.
  `SS0`/`SS1` are latched from the first fully validated cold read; every later
  check must match exactly, and rechecks run after ownership, manual `U` and
  driver release. The latch rejects zero, `0xffffffff`, `0xbadf…`,
  `0x88888888` and `SS1>0xf`.
- Gate every write on the exact card state measured by the read-only RUN06
  capture: target identity/subsystem/class, BAR0, display topology (one GOP
  parented to the target plus at most one pathless console shadow), the pinned
  1 MiB PROM SHA-256 `875f0608…59cce`, chip `0xb77000a1`, memory `0x1800`, GFW
  `0x8b8f/0x3ff/0x10`, `WPR2_HI=0` and PLM `0xffffff8f`. The five 610.43.03
  assets remain length- and SHA-256-pinned and are loaded only after all
  read-only checks.
- `build.ps1 -Gpu GA107-25EC -ExperimentalGA107 -StockProfile …` emits
  `build/ga107-experimental/<profile>/RTX3050-EXPERIMENTAL-<profile>.EFI` with
  a manifest recording the pinned PROM, exact-chip expectations, manual `U`
  confirmation and the selected SS1 policy. `test-all.ps1` adds the matching
  host suite, which loads the actual RUN06 PROM by default.
- Add `tests/test_ga107_experimental.c`: it parses the real PROM (FWSEC
  geometry, FRTS patch at `0x17fe00000`, signature selection), rejects cold
  mutations, invalid `SS0`/`SS1` and a wrong PROM hash before side effects,
  exercises the production display gate and manual `U`/Esc/30-second timeout,
  rejects selector transitions at `U` and at driver handoff, and (when the
  five assets are present) replays twelve app/transaction modes with the real
  core and simulated firmware I/O. Without the assets the suite reports
  `PARTIAL`/`BLOCKED` and does not claim a transaction replay.
- Round the GSP DMEM transfer to a 256-byte Falcon DMA unit: GA107's descriptor
  says `0x980`, which the DMA engine rejects unaligned. The transfer becomes
  `0xa00`, and a range guard rejects the run unless that span stays inside the
  padded `image_size`. GA102's `0x800` needed no rounding.
- Clear `profile_verified` when a display check after cold-state verification
  (armed or post-release) fails, matching `ColdCheck`'s behavior on any
  mismatch instead of leaving a stale verification claim.
- Complete the first full host replay from Windows with the real RUN06 PROM and
  the five generated 610.43.03 assets. Both `entryLatchedSs1*` policies now pass
  `test-all.ps1 -WithLocalFixtures` (profile-lock, experimental, SHA-256 and
  core6GB jobs) and `build.ps1` PE verification. Fixtures/tests were corrected
  for the rounded DMEM span (`0xa00`) and the latched selector expectations
  under the two SS1 policies, and the SHA-256 job now takes its PROM pin from
  `port.h` instead of a hardcoded RTX 3090 hash.
- Document Windows-native asset generation (Python 3.13 + `zstd`, no `make`) in
  `docs/ASSETS.en.md`/`ASSETS.ko.md`; at this pin the upstream generators shell
  out to `zstd` and do not require Python 3.14.
- Restore the console automatically when the panel route is lost between the
  driver release and the first GPU write. `RestoreConsole` closes our own
  EXCLUSIVE PciIo open, calls `ConnectController` for the firmware drivers,
  reruns the display gate and logs `console restore: status=… display=…`. The
  attempt still aborts and halts; the restore only makes the `STOP` message
  readable and is refused once a write, DMA, mapping or FLR has started. The
  host fixture asserts it runs exactly for the lost-route case and never on
  clean, escape/timeout or post-release cold/PROM failures.
- Document `ga107-dual-boot/GUIA-EXPERIMENTAL-GA107.md` (build, USB layout,
  assets, checked preconditions, risks, recovery) and update the GA107 README
  and preflight guide. The default artifact stays read-only; no hardware
  execution of the write build is included, the unlock effect remains
  unverified, and compatibility of the shared GA102/GA10x assets with GA107 is
  not established. The unlock is volatile and writes nothing to the VBIOS.

## Unreleased — GA107 `10de:25ec` read-only diagnostic target

- Add `GU_GA107_25EC`, a compile-time target for the RTX 3050 6GB Laptop
  identity (`10de:25ec`, subsystem `17aa:3d06`, 6 GiB). It selects the existing
  `GU_PREFLIGHT_ONLY` path and has no write-capable profile: experimental GPU
  defines, host write tests, `-ExperimentalUnlock` and stock profiles are
  rejected at compile time and by both build scripts.
- Record instead of pin GA107 PCI revision, BAR0 placement/size, PROM SHA-256,
  selectors, PLM, chip revision, memory size and display topology. Identity,
  class, decode state, capability structure and PROM window bounds remain
  checked; unknown PROM hashes stay unverified.
- Do not enforce Secure Boot on this target; query and log the variable so the
  report carries the boot state.
- Add `tests/test_ga107_preflight.c` (synthetic GA107 config, BAR and GOP) to
  the host mocks and to `test-all.ps1 -Gpu GA107-25EC`. It asserts zero MMIO
  and config writes, DMA, FLR, ownership, arming and prompts.
- `build.ps1 -Gpu GA107-25EC` emits `build/ga107/RTX3050-6GB-LAPTOP-PREFLIGHT.EFI`
  with manifest mode `ga107-diagnostic-preflight-only` and no pinned PROM hash.
- Extend the GA107 capture without adding any write, reset, DMA or ownership:
  PCIe Link Cap/Status (speed and width), BAR0 granularity and a ReBAR state
  derived from the aperture size vs. VRAM, a full display-controller inventory
  with iGPU presence, the PCI parent BDF of each GOP (panel route source) and
  PMC/GSP straps. The fuse block is deliberately not probed (an unclocked fuse
  read can stall the GPU before the report is flushed); the report states this.
- Decode PCIe link width as the lane count itself (a hardware run exposed an
  off-by-one that printed x17/x9 instead of x16/x8). When hybrid firmware leaves
  the dGPU undecoded, still report identity and link from the raw config, log
  `GA107 hybrid note`, and skip BAR0/PROM/MMIO by design instead of claiming the
  PCIe capability is missing.
- Locate the `NVGI` image inside the 1 MiB PROM window and log its offset plus a
  SHA-256 of the bytes from that offset. A VBIOS dumped from Windows does not
  start with the PCI `55AA` signature and is shorter than the window, so the
  whole-window hash cannot be compared with it directly; the per-offset hash can.
  The window's first 64 bytes are also logged, and the whole window is written to
  `RUNnn/PROM.BIN` (USB file I/O only, no GPU access change) so a mismatch can be
  analyzed offline.
- Hardware runs settled the format question. The BAR0+`0x300000` window does
  start with a valid PCI option-ROM header (`55 AA`, size byte 127 -> 65,024 B,
  `VIDEO` at `0x0E`, `IBM VGA` at `0x1E`) and carries `PCIR`/`NPDE`/`NVIDIA` but
  no `NVGI`; the GPU-Z dump is `NVGI`-headed and embeds that same window starting
  at `+0x9400` (`prom in stock: 37888`). Comparing the two files gives a common
  prefix of exactly 752,128 bytes and every `PCIR`/`NPDS`/`NPDE`/`RPR`/`LU`/`UPR`
  structure at the same relative offset, so the earlier "mismatch" was an
  alignment/container artifact rather than evidence of a modified PROM. The only
  divergences (5,691 bytes in 24 ranges, all between `0xB7A00` and `0xEA55C`) are
  `NPDS`/`RPR`/`LIC`/`ULF` metadata that the raw window reads as erased `0xFF`
  while the driver-supplied image carries it. That is a read-path difference in
  the ROM tail, not a code difference: this comparison proves the two reads are
  consistent, not that the image is authentic, so it does not by itself rule out
  a modified VBIOS that both paths would report identically.
- Capture the whole safe read-only set in one boot instead of one run per
  question. Two new GA107 stages: `firmware-tables` (right after `secure-boot`,
  before `target`, because it only walks firmware RAM) writes up to 33 ACPI
  tables to `ACPI.BIN` and the SMBIOS table to `SMBIOS.BIN` (SMBIOS3 preferred,
  2.x fallback, real end-of-table walk); `full-capture` (after `bar0`, so the
  MMIO reads know the discovered BAR size, and before `prom`) writes
  `CONFIG.BIN` (4 KiB of config space), `PCI.BIN` (every `EFI_PCI_IO`: BDF,
  identity, 256 config bytes), `EDID.BIN` (active, else discovered; up to 4
  blobs of 128-4096 bytes) and `MMIO.BIN` (11 fixed offsets only). Every file is
  self-describing (ASCII magic + little-endian header) so an empty capture is
  still a valid file. New `GuRead32Optional`/`GuConfigReadOptional` do not set
  `Gu.fault`: a missing table, an EDID-less panel or an unreadable register is
  logged and recorded with value 0 plus its status instead of aborting, so
  `full-capture` still passes and only log/file I/O failure fails the run.
  Explicit exclusions: fuse block, PMU/clock/thermal, BAR1/BAR3, PROM beyond
  the 1 MiB window, and any write, reset, FLR, DMA or driver release.
- Complete the ACPI walk after the first full hardware capture hit the old
  record cap exactly at 33. `ACPI.BIN` now also includes the XSDT/RSDT itself
  and follows the FACP's `X_DSDT`/`X_FIRMWARE_CTRL` pointers (with the 32-bit
  fields as fallback) to capture the DSDT and FACS, which are not listed in the
  XSDT. The record cap rises to 64 and the ACPI budget to 2 MiB; entries are
  deduplicated by address and a new `GA107 ACPI extras: dsdt=... facs=...`
  line states whether both were included. The host fixture now mirrors real
  firmware (FACP points at DSDT/FACS, legacy fields zeroed) and asserts 45
  records are kept, so the old 33-entry truncation cannot return silently.
## Unreleased — benchmark accepts the GPU on any PCI bus

- Completes the benchmark bus change deferred in b18dd91. The native benchmarks still
  require exactly one card with the selected name at domain 0, device `00.0`, but no
  longer require bus `01`, and they print the PCI location CUDA reports instead of a
  fixed `0000:01:00.0`. Reported in the issue #368 follow-up (RTX 3090 FE on bus 02).
- `run-benchmark.ps1` takes the bus from `nvidia-smi` (still exactly one NVIDIA GPU),
  refuses a location change between its two queries, and refuses any trial whose
  `pci` is missing or differs from that location. `compare_results.py` already binds
  trial `pci` to the recorded settings, so a run on bus 02 cannot be compared with a
  run on bus 01.
- Host tests: runner scenarios for bus 02 success, trial PCI mismatch/missing and a
  settings-query bus change; comparison tests for bus 02 pairs, a bus change between
  runs and a trial PCI change. Executables built earlier still require bus `01`;
  rebuild to pick this up. No GPU, CUDA build or hardware run was involved.

## Unreleased — preserve captured state in host qualification fixtures

- Initialize the app mock's PCI attributes from its captured command, including
  BME-on inputs, rather than the original command=3 default. Apply this only during
  setup so deliberately inconsistent attributes still fail the production guards.
  This fixes the false command=2/cache=300 failure reported in issue #129.
- Check PROM bytes against the selected machine/LOCAL profile's hash in the SHA
  host test, as identified in issue #105. Preserve the fixed GSP hash and independent
  SHA vectors; a changed file or another profile's pin still fails.
- Run capture-fixture constructor/port regressions in test-all without firmware
  assets. A separate RAM-only matrix covers compiler variants and compiled stale
  cache/fixed-PROM mutations. These are fixture checks, not EFI/vendor transactions
  or new hardware qualification. LOCAL still requires its complete 22 actual-input
  jobs; changing the test sources invalidates older source-bound evidence.

## Unreleased — connect reviewed RTX 3060 families to local capture and replay

- Add bounded generic read-only capture for the exact `248710de` and `250410de`
  RTX 3060 12GB identities. Preserve target pinning, BAR and MEM/BME restrictions.
- Couple each admitted PCI identity to its exact chip revision, VRAM and reviewed
  nvgop version/code hash. Preserve existing GA102 combinations; new 3060 tuples
  require the recorded `60010` code.
- Require full driver-release replay for every generated profile, including
  EDID-present firmware. Older EDID-present evidence must be regenerated.
  Generalize the host model's image sizes, stops, version and display-child count.
- Extend synthetic admission and release matrices across GA102/GA104/GA106.
  Aggregate LOCAL generation remains unsupported. These changes add experimental
  per-machine candidates, not another hardware success or a universal support claim.

## Unreleased — preserve valid late PCIe capability layouts

- Match PCI configuration save bounds to the existing parser: aligned PCIe v1
  capabilities may start as late as `0xec`, while v2 may start as late as `0xc4`.
  Reject invalid offsets and unknown versions before device access.
- Exercise production save, FLR and restore with RAM-only PCI services across
  six layouts, IO/MEM command states and failure scenarios. Keep reset wait,
  one-reset-only, status-write restrictions and containment checks.
- Include layout regressions in the host test runner and extend captured-config
  model tests to both layout boundaries. These are synthetic host tests, not
  full firmware transactions or new hardware compatibility evidence.

## Unreleased — discover the diagnostic target bus and replay captured PCI layouts

- Automatically discover the single NVIDIA diagnostic target's nonzero PCI bus.
  Pin its handle, interface, identity and BDF across callbacks and final revalidation;
  target loss or drift invalidates the capture. Keep existing GPU/BAR/read restrictions.
- Preserve optional explicit `-TargetBus` constraints through probe builds and resumed
  new-machine captures; reject a different or ambiguous target before archive/copy/build.
- Validate real captured PCI capability offsets and IO/MEM state in host tests.
  Retain historical capability-layout and malformed-input regressions separately.
  Add synthetic capture-model, bus-boundary and mocked build/resume regressions.
- Accept exact JSON Int32/Int64 schema and exit-code values on Windows PowerShell
  and PowerShell 7, while continuing to reject strings, floats, booleans and nulls.
- This improves discovery and host portability; it adds no hardware validation or
  new GPU admission. No transaction implementation, real EFI execution or GPU test is included.

## Unreleased — separate GPU family traits, firmware templates and machine pins

- Centralize exact GA102/GA104/GA106 chip revisions and current PCI-ID/VRAM
  admission rules. Fixed profiles select a family; legacy LOCAL headers retain
  captured literal values and the existing GA102 admission combinations.
- Factor identical console/EDID/nvgop fingerprint tuples into independent fixed
  firmware templates. LOCAL inherits none; identity-only probes gain no write traits.
- Preserve the shared transaction/layout implementation and all exact subsystem,
  PROM, BAR, path, topology and runtime safety checks. No new hardware support,
  GPU register-map admission or automatic LOCAL generation is added.
- Include the new headers in required provenance inputs and diagnostic manifests.
  Add compile-only family/card/firmware boundary regressions and EN/KO architecture docs.

## Unreleased — RTX 3080 display-routing observations

- Integrate PR #39's contributor research and bounded read-only Windows
  QueryDisplayConfig/DXGI collector. Preserve the original unlock, probe and
  inventory collector paths.
- Display routing observed in Windows does not establish pre-boot GOP ownership
  or unlock support. The device-ID match flag refers to this recorded research
  machine, not generic compatibility. The collector is compiled, not executed,
  during maintainer integration checks; no new hardware evidence is added.

## Unreleased — B660M / Colorful RTX 3090 Ti internal profile

- Integrate PR #77's exact GA102 profile on the existing BIOS 4003 aggregate
  console path; preserve all runtime release/ownership/firmware checks.
- Keep the profile internal-only at the wrapper selector: the contributor reports
  one internal-ESP cold boot and no USB run. No new USB staging identity is admitted.
- Update EN/KO GPU support and exact configuration guides. Hardware evidence is
  contributor-reported; current host/build checks are not a maintainer hardware run.
- Full private-fixture transaction replay is not available for this profile until
  its captured FWSEC image pin and private inputs are supplied; no layout is inferred.

## Unreleased — offline compatibility reports and comparison

- Add a Python-only, read-only checker for existing probe captures. Reuse the
  generator's structural, driver-code and PROM checks without profile generation,
  FWSEC execution, host-test evidence changes or hardware operations.
- Explain candidate, missing-data, out-of-scope and invalid-data results in English
  or Korean. Automatic local-profile scope is separate from exact fixed profiles;
  a candidate is not hardware verification or write-build eligibility.
- Format-2 JSON reports include typed model/topology observations for issue review,
  preserving unknown values and graph completeness. Exclude private paths, serials,
  memory addresses, PROM/capture hashes and firmware contents. Upload nothing.
- Add bounded, schema-validated comparison of two checker reports, distinguishing
  different observations from unavailable data and deferring across checker/policy
  versions. No report can authorize an unlock or cause a command to be executed.
- Connect the optional report to the existing compatibility issue form and EN/KO
  guides. Windows inventory and manually entered model reports remain welcome.

## Unreleased — local profiles: per-machine PCI bus, optional iGPU, optional EDID driver; MSI B550M / RTX 3090 evidence

- `GU_TARGET_BUS` (default `1U`) replaces the literal bus `1` in `GuCheckConfig`, `GuTargetConfig`,
  `full-release.c` and `prepare-console.c`. A non-default value compiles only with
  `GU_PROFILE_LOCAL`. For all five reviewed profiles, headless and manual builds, the objects of
  `full-release.c`, `prepare-console.c`, `checks.c`, `port.c` and `diagnostic.c` match the
  current main baseline byte for byte except for COFF creation timestamps.
- `make-profile.py` accepts any nonzero bus at segment 0, device 0, function 0 and writes
  `GU_TARGET_BUS`. It no longer requires an integrated GPU: none or one is accepted; with none the
  RTX must own the only GOP in the graph, and a capture set that gains or loses an iGPU between
  boots is refused. It accepts a graph in which no handle has an active `EdidDiscovered` opener and
  then writes `GU_NO_EDID_DRIVER 1` and no `GU_EDID_*` constants.
- `GU_NO_EDID_DRIVER` (local profiles on the non-aggregate headless build only; other builds refuse
  it at compile time): the release skips the EDID stage and stops only the NVIDIA GOP driver after
  the console detach. Any live driver on a display child stops the release before that stop. Such
  a profile's evidence gains a 20th job, a replay of the whole `GuReleaseGop` on its own graph,
  driver image, PROM and PCI config (`test_headless_full.c`). `make-console-fixture.py` takes
  `--no-igpu` and `--no-edid-driver`.
- `proven.json` admits nvgop `0x60009` (`.text` `d045cee2...`), released cleanly three times on
  the machine in [evidence/b550m-3090-usb](evidence/b550m-3090-usb/README.md): MSI B550M PRO-VDH
  WIFI, Ryzen 7 5700X (no iGPU), MSI RTX 3090 at `0000:2b:00.0`, no EDID driver, headless USB.
  Locked to unlocked at n=4096: FP16 64.3 to 110.9, BF16 66.2 to 115.9 TFLOPS, FP32 unchanged.
- Preserve the merged strict probe-record parser, callback drift tests and PROM allocation-return
  checks. Benchmark selection stays at bus `01`; its unfinished bus option is not restored.
- Admission and fixture generation share strict graph completeness checks; target probe/graph BDFs
  must agree. No-EDID children require unique complete paths, replayed from their recorded bytes.
- Bind the no-EDID report flag and required release replay to one exact boolean header define.
  Reject missing/ambiguous defines, malformed observations and header/report disagreement.
- Capture-free generator and release regressions cover bus/iGPU/EDID variants and one/two children,
  IO off/on and both admitted VRAM sizes. These tests are not additional hardware evidence.

## Unreleased — probe: non-01 PCI bus and PciIo attribute record

- The generic probe takes its deep-read bus from `GU_PROBE_BUS` (`research/profile/build-probe.ps1
  -TargetBus`, default 1). The default keeps the same deep-read BDF check; a non-default bus compiles
  only into the read-only diagnostic build. Many AM4/B550 boards put the CPU x16 slot on another
  bus (for example `0x2b`), where the probe could only inventory the card.
- The checked probe records the PciIo attribute cache once, with `EfiPciIoAttributeOperationGet`,
  before its final raw-state recheck (`pci-attributes status= value=`). `make-profile.py` requires
  that record and refuses a capture whose IO/MEM/BME attribute bits differ from the PCI command
  register: `full-release.c` `CapturePermit` would stop the release there, after the console was
  already detached. Captures from an older probe must be taken again.
- Benchmark selection is unchanged: the native benchmark still requires bus `01`.
- Refuse malformed or ambiguous PciIo attribute records, including a damaged record beside a valid one.
- Host tests: the generic probe suite also runs at bus `0x2b`; a non-default bus is refused outside
  the diagnostic build; the attributes mock fails on any operation other than Get. Attribute
  callbacks that change MEM/BME/configuration/BDF/interface prevent all dependent reads; a
  failed Get with a plausible partial value retains its failure status. No reviewed
  profile, release path or generator admission rule other than the attribute record changes.

## Unreleased — recheck PROM read state after allocation

- Recheck the exact PCI interface, identity, all 64 configuration DWORDs and MEM1/BME0
  after PROM buffer allocation, before dependent reads. Preserve both IO-enabled and
  IO-disabled reference configurations. A later buffer-free error no longer replaces
  an earlier read/hash/configuration error.
- Extracted the shared safety idea from PR #53 without its MSI profile, proposed
  attribute policy or the #49 support expansion. No hardware support is added.
- `internal-boot/boot/test-prom-boundary.ps1` uses synthetic RAM and the real SHA-256
  implementation for all five reference profiles, manual and headless configurations.
  Tests cover service-return drift, partial reads and combined read/cleanup failures.

## Unreleased — harden GA106 observation and integrate the fifth profile

- Preserve current GA104/GA102 profiles, LOCAL gates, ownership checks and TF32 tools
  while adding the exact H610M GA106 headless USB profile. Keep the README GPU-based.
- Apply bounded BAR/MEM/BME and allocation-return identity checks to the new named
  probes and USB diagnostic path. Keep generic discovery inside its existing GA102 envelope.
- Refuse existing or unreadable image/PROM dump files. Observation staging requires an
  archived/empty capture set; EFI absence checks assume no concurrent writer and are not
  an atomic exclusive-create primitive.
- Validate typed observation capabilities, exact profile/defines, source and platform
  config digests and EFI hashes before staging. Diagnostic builds exclude generated
  unlock headers entirely. Use the shared bounded PE parser for offline fingerprints;
  missing/failed MMIO stays null, never a fabricated zero.
- Contributor physical evidence remains pinned to original PR #30 `4b748f5`.
  Current integration has host/build verification only, with no new EFI or GPU execution.

## Unreleased: Gigabyte H610M H / RTX 3060 12GB GA106 machine profile (headless USB)

- Added `-DGU_PROFILE_H610M_3060` (`-HardwareProfile h610m-3060` in `unlock/build.ps1`,
  `research/headless/build-usb.ps1`, `boot/test-cold-precheck.ps1`, `boot/build-diagnostic.ps1`
  and `unlock/test-all.ps1`) for Gigabyte H610M H BIOS FC, Core i5-14400 and Gigabyte RTX 3060
  12GB (GA106, `10de:2504`/`1458:4096`). It uses the non-aggregate single-RTX console and is the
  first GA106 entry. It pins the 12 GiB layout (`frts=0x2ffe00000`) and FWSEC-FRTS at PROM
  `0x416bc` (`0xea00` bytes).
- Added a read-only probe path for new machines. `GU_PROFILE_PROBE_H610M_3060` pins only the PCI
  identity and refuses to compile with any release or unlock define.
  `build-diagnostic.ps1 -UsbMedia [-DumpProm]` and `research/headless/build-observe-usb.ps1` /
  `stage-observe-usb.ps1` build and stage the observation EFI on a USB stick. A USB diagnostic
  returns to the firmware BootOrder on failure, because it performs no driver release or GPU writes.
  `research/headless/fingerprint_probe.py` derives profile candidates offline.
- `test-all.ps1` takes `-HardwareProfile` and `-PeBase`. The defaults are unchanged.
- Contributor-reported hardware result: one clean USB transaction, with direct Windows start
  and both displays recovered. torch.mm n=8192 medians: BF16 27.2 → 46.3 and FP16 27.1 → 46.6
  TFLOPS. [Evidence](evidence/h610m-3060-usb/README.md).

## Unreleased — include TF32 in future benchmark runs

- Add explicit TF32 Tensor GEMM with FP32 input/output buffers and FP32 accumulation
  to the 3090 / 3090 Ti / 3070 Ti measurement sources, after the existing three modes.
  Preserve 4096 matrices, two-second warmups and 30 samples per mode.
- Require protocol-2 metadata and four distinct result modes in the runner. Refuse
  nonempty NVIDIA_TF32_OVERRIDE rather than silently measuring overridden FP32 work.
- Preserve reading/comparing completed legacy three-mode results; compare only matching
  three-mode pairs or matching four-mode pairs, with existing provenance checks intact.
- Update English/Korean benchmark guidance. This change prepares future measurements;
  no new GEMM run or TF32 throughput result is claimed.

## Unreleased — integrate the fourth exact-machine profile

- Preserve the local-profile evidence gates while adding the reviewed B660-PLUS /
  GA104 RTX 3060 identity to USB staging. Its write builds require the headless USB route.
- Require exactly one held exclusive PCI ownership record in aggregate decode-restore
  checks, matching the existing direct-console policy. Reject missing/duplicate/drifted
  records before the restore gate; this corrects an existing aggregate-path omission.
- Keep generic deep capture and local profile generation within their existing GA102
  envelope; this exact GA104 profile does not widen those paths.
- Retain contributor measurements and original build hashes at PR #24 `60ae7e4`.
  Current-main integration has no new physical boot claim. Refresh both READMEs,
  compatibility tables and USB guidance with that boundary.

## Unreleased — profile: ASUS PRIME B660-PLUS D4 / RTX 3060 12GB (two-child aggregate console)

- New profile `-DGU_PROFILE_B660PLUS_3060` (`-HardwareProfile b660plus-3060`,
  `ASUS-PRIME-B660-PLUS-D4-3010-RTX3060`): GA104 RTX 3060 12GB `10de:2487` subsystem `10de:1530`,
  12 GiB (`0x3000`), BAR0 `0x82000000`, FWSEC-FRTS at `0x416b4`/`0xea00` (VBIOS 94.04.71.00.87),
  ASUS PRIME B660-PLUS D4 BIOS 3010. Console, combo-splitter, EDID and nvgop fingerprints are
  identical to the B660M / 3070 Ti profile; constants derived from three agreeing read-only probe
  captures, the last in the normal multi-monitor boot state. Headless USB only. Requires CSM
  disabled (with CSM on, the BIOS INT10 driver owns the card and BAR0 moves, which the checks
  refuse).
- Contributor-reported hardware verification from a USB stick, two full-shutdown boots: first
  with the original contribution's build (on the unmerged per-machine pipeline branch), then
  with the original PR #24 build at `60ae7e4` (wrapper `809f483f...` with cold-precheck hardening, which passed;
  child `be538381...`, byte-identical in both). Both: clean transaction (`SS0=0x88888888 SS1=0x8`,
  one FLR, `clean=1`), Windows started directly with all monitors restored. PyTorch/cuBLAS GEMM
  n=4096, FP32 accumulate, 30-sample median, locked (full shutdown, no stick) → original PR
  build: FP16 26.12 → 49.07, BF16 25.77 → 49.41, TF32 12.98 → 25.06, FP32 7.99 → 7.98 TFLOPS
  (first build: 50.04 / 50.23 / 25.24 / 8.03).
- `GU_CONSOLE_MULTI_CHILD` / `GU_CONSOLE_CHILD_COUNT`: generalize the aggregate console to a GPU
  that drives more than one display child — one active console GOP child plus EDID-only siblings.
  `prepare-console.c` and `full-release.c` pin every child by path and require each sibling to be
  EDID-only (no GOP or TextOut) from the same EdidAgent; the existing per-child EDID detach loop
  then releases all children before nvgop. Existing single-child and direct-console layouts
  are retained; the aggregate ownership gate is hardened above. Aggregate-GOP identity hardening (`AggCandidate`/`AggDriver`)
  is preserved. Based on the three-child Z690 work in the `GinzaTech/codex/rtx3060ti-windows` fork,
  generalized to a profile-driven child count.
- Host tests: `research/profile/test-b660plus-3060.ps1` (16 jobs: preflight/port/transaction
  against this card's real PROM and the stock assets, all EFI/MMIO/DMA simulated) and
  `internal-boot/boot/test-aggregate-graph-b660plus.ps1` (WebAssembly replay of the real two-child
  console graph through the compiled `Consumers`/`FullConsumers`/`FullExpected`, plus eight
  fail-closed mutations). The contributor reports all passed; the 16 private-fixture jobs
  were not independently rerun during integration. Mock/replay only, no GPU or firmware access. The PROM and
  capture fixtures stay local and git-ignored under `research/profile/local/`.

## Unreleased — harden the per-machine pipeline before integration

- Bind all diagnostic dumps to the wrapper's validated launch root. Preserve fixed-profile
  hash-only PROM diagnostics; generic PROM dumping is limited to one reviewed GA102 PCI
  identity, MEM1/BME0, BDF and BAR resource envelope with a final identity/config recheck.
  Complete the MMIO batch before logging or file-service calls.
- Reject malformed/truncated loaded PE headers, sections, relocation blocks and code/Stop
  ranges; bound runtime code hashing as well as offline generation.
- Require format-2 evidence with exactly 19 expected jobs, four fixtures, profile report
  identity and an ordered build-input manifest including EFI runtime and EDK2 headers.
- Archive earlier local captures when resuming. Describe the experimental local workflow
  in both READMEs without adding a fourth hardware-verified profile.
- The byte-identical wrapper claim below describes the original contribution's private
  capture rebuild, not this hardened integration. No new physical boot is claimed.

## 2026-10-25 — per-machine pipeline: probe → local profile → tests → stick

- `research/profile/new-machine.ps1`: one resumable command for a machine without a reviewed
  profile. Stages the generic read-only probe on a USB stick, then (after two probe boots)
  generates a local profile, runs its host tests, builds the headless USB package, and with
  `-StageUnlock` stages it. Files only; booting is always manual. See
  [docs/NEW-MACHINE.en.md](docs/NEW-MACHINE.en.md).
- Generic probe `-DGU_PROBE_GENERIC` (`research/profile/build-probe.ps1`): records every NVIDIA
  display controller instead of one known card and dumps the PROM to `PROM.BIN`; compiles only
  into a read-only diagnostic build. `-DGU_USB_PROBE` lets the diagnostic log to the USB stick
  it booted from, like `GU_USB_MEDIA`.
- `research/profile/make-profile.py` derives every `machine-profile.h` constant from the
  captures' own ownership graph, driver dumps and PROM (via `fwsec-locate`, the production
  VBIOS parser on the host), and refuses captures outside `research/profile/proven.json` or
  that disagree between boots. On the X870 / RTX 3090 Ti captures it reproduces all 25 reviewed
  constants and both host fixtures exactly, and the resulting USB pair is byte-identical to the
  hardware-verified one (wrapper `19a145a2...`, child `6ffe6165...`).
- `-DGU_PROFILE_LOCAL` / `-HardwareProfile local` (`unlock/build.ps1`, `build-usb.ps1`,
  `test-cold-precheck.ps1`): includes the generated, git-ignored `unlock/profile-local.h`.
  Write builds and `stage-usb.ps1` require `research/profile/local/test-results.json` from a
  passing `research/profile/test-profile.ps1` bound to the exact header, fixtures and source
  tree; headless USB only.
- `research/profile/test-profile.ps1`: the reviewed-profile host jobs made generic for the local
  profile (19 jobs incl. the production transaction against the card's real PROM), plus
  `test_make_profile.py` refusal cases built by mutating the machine's own captures.

## Unreleased — integrate the third profile with matched benchmark evidence

- Preserve the hardened pre-release checks while integrating the exact X870 /
  RTX 3090 Ti USB profile. Historical contributor measurements retain their
  original build provenance; the merged build has no new physical boot claim.
- Match benchmark GPU selection, executable hashes and offline comparison across
  3090 / 3090 Ti / 3070 Ti. Build manifests include only the selected model's
  artifacts and shared DLLs; missing or duplicate selected executable hashes
  reject before execution. The default 3090 protocol is unchanged.
- Refresh English/Korean README and compatibility entries with all three exact
  profiles, contributor evidence and the X870 USB-only installation boundary.

## 2026-10-25 — Gigabyte X870 / RTX 3090 Ti machine profile (headless USB)

- Added `-DGU_PROFILE_X870_3090TI` (`-HardwareProfile x870-3090ti` in `unlock/build.ps1`,
  `research/headless/build-usb.ps1`, `boot/test-cold-precheck.ps1`): Gigabyte X870 AORUS ELITE
  WIFI7 BIOS F13d, Ryzen 7 9800X3D, ASUS RTX 3090 Ti `10de:2203`/`1043:8870`. Non-aggregate
  single-RTX console. The card reports `0x5ff4` MiB, so the WPR layout sits 12 MiB lower than on
  the B650M (`frts=0x5ff200000`); FWSEC-FRTS is at PROM `0x41758` (`0xea00` bytes).
- Contributor-reported hardware verification from a USB stick: three clean transactions (two full shutdowns, one Windows
  restart), direct Windows start with display recovery, cuBLAS GEMM n=4096 medians BF16
  81.0 → 150.2 / FP16 80.4 → 149.3 TFLOPS. The original `7b578247` contribution reports
  byte-identical rebuilds of the measured pair (wrapper `19a145a2...`, child `6ffe6165...`).
  These hashes do not identify the later hardened merged build.
- Per-profile test pins for the X870 cold-state line and FWSEC-FRTS location.
- `benchmark/compute-benchmark-3090ti.cu`; `build.ps1`/`run-benchmark.ps1` take
  `-Card 3090|3090ti|3070ti` (default `3090`) and `build.ps1 -AllowUnsupportedCompiler` for MSVC
  14.4x with CUDA 12.6.

## Unreleased — harden the pre-release cold-state read

- Validate memory decoding, disabled bus mastering, the exact raw BAR0 and the
  existing BAR descriptor/end-tag/checksum policy before any cold-state MMIO.
- Re-resolve the original handle and require the same PciIo, BDF and complete
  configuration snapshot before and after the resource allocation/free calls.
  No release/unlock authority is created by this read-only pre-check.
- Expand fixture-free pre-check tests with zero-MMIO negative cases for invalid
  decode/resources, failed services and service-return identity/config drift.
  The wrapper skips release/unlock when prerequisites cannot be verified.
- These are software guards, not an atomicity or hardware-safety proof. Existing
  hardware reports predate this hardening and do not validate the changed build.

## 2026-10-25 — headless USB media and read-only cold pre-check

- `-DGU_USB_MEDIA` (`internal-boot/unlock/build.ps1 -UsbMedia`, `research/headless/build-usb.ps1`):
  the headless wrapper and child run from a FAT32 USB stick and accept only the USB
  device they were loaded from instead of a pinned internal ESP GUID. The Windows ESP
  GUID, child SHA256 contract and every exact-profile check are unchanged.
  `research/headless/stage-usb.ps1` copies the package with hash verification.
- All full-unlock wrappers now run a read-only cold-state pre-check (`GuPeekCold`)
  after the Esc window and before any driver release. A non-cold GPU (restart, already
  unlocked, initialized WPR2) takes the existing skip path to Windows instead of
  releasing the display and stopping at `VerifyCold`.
- USB builds return `EFI_NOT_STARTED` to the firmware boot order when a failure occurs
  before driver release, so a default-boot stick falls through to Windows Boot Manager.
- New fixture-free host tests: `internal-boot/boot/test-cold-precheck.ps1` (pre-check
  cases including zero-MMIO failure paths, plus full-flow gates) and a USB-media case in
  `test_headless.c` (internal-partition load refused before any hardware effect).
- See [docs/HEADLESS-USB.en.md](docs/HEADLESS-USB.en.md).

## Unreleased — issue #21 handoff and controlled benchmark comparison

- Inspired by Doug Sharp's same-machine before/after evidence in issue #21,
  preserve build/runtime/GPU-setting provenance with each benchmark run and
  hash the completed raw evidence. Check recorded GPU settings after each trial.
- Add an offline comparison tool with explicit same-machine confirmation,
  protocol/metadata checks, median-of-three ratios and the FP32 control change.
  Partial, mismatched and modified evidence is refused. Existing GPU workload
  and EFI/boot behavior are unchanged; no new hardware support is claimed.
- Record attachment provenance, source-review findings and missing launcher/
  firmware provenance in `docs/research/ISSUE21_HANDOFF.ko.md`. The contributed
  EFI sources remain a local research input, not an integrated executable path.

## 2026-10-24 — v0.3.1 variable headless display-child discovery

- Fixed preflight rejection when ASUS firmware exposes three RTX display
  children instead of exactly two. The wrapper now discovers and validates up
  to four unique RTX display children, then releases each guarded EDID
  connection before the NVIDIA GOP.
- The rebuilt wrapper completed automatic unlock and Windows handoff on the
  same system. The user observed the RTX display go dark during release and
  return after Windows started. No new performance benchmark was run for this
  build.
- Release remains source-only. Do not publish local EFI binaries, firmware,
  PROM captures, raw boot logs, partition identifiers or machine-local config.

## 2026-10-24 — GA104 RTX 3070 Ti machine profile (second verified machine)

- Added compile-time machine profiles in internal-boot/unlock/machine-profile.h:
  -DGU_PROFILE_B650M_3090FE (default, original verified machine) and
  -DGU_PROFILE_B660M_3070TI. PCI/subsystem, BAR0, chip/VRAM, PROM, root-port,
  display-path and all EFI driver fingerprints are profile constants; a build
  remains exact-machine and a user-editable file never selects them.
- New aggregate-console headless topology (GU_CONSOLE_AGGREGATE) for hosts
  without a second display GPU: nvgop owns the target PCI function, the AMI
  GOP combo splitter serves the console through an aggregate GOP, and the
  wrapper releases the nvgop/EDID/combo/text chain instead of the two-child
  nvgop console used on the B650M profile.
- Hardware verified on TUF GAMING B660M-E D4 BIOS 4003, i7-12700F, MSI
  RTX 3070 Ti: one headless unlock transaction, direct Windows start with
  display recovery, cuBLAS GEMM n=4096 medians FP16 88.7 / BF16 88.6 TFLOPS.
  S3 sleep still invalidates the unlock; no resume path exists.
- internal-boot/unlock/build.ps1, research/headless/build-unlock.ps1,
  Configure.ps1 and Headless.ps1 take -HardwareProfile (default b650m-3090fe);
  installer board/BIOS gates follow the built package profile. The B650M
  profile keeps its original code paths and constants behind the same checks.
- Added a read-only diagnostic probe (probe.c, -DGU_DIAGNOSTIC_PROBE) used to
  fingerprint new platforms; it performs no writes and is compiled into
  diagnostic/headless wrapper builds.

## 2026-10-24 — v0.3.0 headless internal handoff, public setup and recovery

- Verified one internal headless boot on the exact ASUS BIOS 3057 / RTX 3090 FE
  system: RTX GOP 1 → 0, one successful unlock transaction, direct Windows
  return and three Tensor benchmark trials. FP16/BF16 medians were
  124.969948/128.931534 TFLOPS. No active AMD display was required; the CPU
  still has an iGPU, and other boards/CPUs/headless USB are not validated.
- Added a separate headless compile profile: two reviewed EDID children, exact
  NVIDIA ownership release, zero-physical-GOP policy, file-only child logging,
  TPL-protected observations and original PROM/cold/containment/cleanup gates.
- Added public configuration/build provenance, stage/register/confirmed automatic
  promotion and Windows-first recovery. Registration preserves default priority;
  promotion explicitly orders Headless then Windows and saves Fast Startup
  recovery data before mutation. Source/include/config/asset contracts are rechecked.
- Rewrote English/Korean README and setup guides, retained distinct legacy USB
  and AMD-display paths, and published sanitized headless evidence. Firmware,
  PROM/BIOS, private partition configuration and generated EFI images stay local.
- Original manual child, automatic child and automatic wrapper EFI hashes remain
  identical. Public installer mutation paths are mock-tested; cross-machine
  registration, repeated cold-boot reliability and sleep/resume remain unverified.

## 2026-10-23 — v0.2.0 internal handoff and experimental automatic boot

- Added a separate `internal-boot/` source tree; original USB release source and EFI remain unchanged.
- Reviewed RTX console/EDID/GOP release, original IO/MEM restoration without BME, and direct Windows handoff. Original unlock transaction and card guards retained.
- Discovered display ADR per boot while pinning PCI ancestry, GPU identity and subsequent whole-path checks. Allowed only old CED/URD status clearing after successful unlock; other config changes still fail.
- Added precise handoff failure stages and config differences. Internal manual handoff and Tensor performance were verified on one BIOS 3057 system.
- Added a separate compile-time automatic child with two Esc windows, strict input failures, fresh hardware gates and rejection of unexpected owners. Automatic firmware boot remains unverified.
- Added local partition configuration, builds, stage/manual/automatic/recovery scripts and bilingual walkthroughs. Private partition GUIDs, firmware/PROM and raw boot graphs are excluded.
- Public-source builds reproduced all four locally installed EFI hashes. Public installer registration/promotion remains experimental; host and policy tests are not hardware evidence.

## 2026-10-23 — International documentation and compatibility inventory

- English default README and complete English USB, assets, build, compatibility, benchmark and results guides; Korean README and guides remain available through language links.
- Added a local read-only Windows model/version inventory and manual compatibility issue form. Private identifier fields and PnP instance suffixes are excluded; reports never authorize unlock.
- Added a staged portability design distinguishing host discovery, GPU policy, software tests and hardware evidence. This update adds no new write-enabled EFI profile or hardware support.
- USB package readme links both languages. Refreshed the public source inventory for these documentation/tool additions; successful EFI and its corresponding C/header hashes are unchanged.

## 2026-10-20 — Windows GPU UNLOCK public case study

- Base: rough2515-hub/rtx3080-unlock-public at a08254d269af30ace9e57237abd3d8e6c261e8f5; original core and licenses retained.
- Local changes made 2026-10-19/20: exact RTX3090 24GiB and AMD iGPU identity checks, memory layout, firmware ownership/PCI access checks, default read-only mode, explicit experimental profiles, immutable entry-selector latch and one SS1 write for entryLatchedSs1Full, phase guards, corresponding host mock tests.
- Modified upstream files: unlock/app.c, app_io.c, build.ps1, checks.c, checks.h, port.c, port.h, test-all.ps1, tests/test_app.c, test_checks.c, test_efi_transaction.c, test_master_attributes.c, test_pe.py, test_port.c, test_sha256.c, vendor/unlock_610.c. Additional RTX3090 tests are under unlock/tests/.
- Public packaging only: portable LLVM defaults, configurable MSVC environment and PE negative tests that inspect the selected profile rather than requiring a separate preflight build; no further GPU transaction changes. Success EFI is tied to hashes of the corresponding C sources and headers. Changed source files carry dated notices; C notices share an existing line to preserve diagnostic __LINE__ values and reproduce the successful EFI byte for byte.
- Added Korean USB/ASUS boot handoff guide, measured results and benchmark sources. Changed benchmark device selection to RTX3090, added inspect-only mode, and kept the original GEMM helper/measure path.
- The release deliberately excludes NVIDIA firmware, drivers, CUDA DLLs, original PROM dumps, private paths, credentials and unrelated repositories.
- Direct Windows chainload and internal disk automatic boot are not implemented.
