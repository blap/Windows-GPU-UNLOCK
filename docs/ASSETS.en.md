# Prepare the firmware assets

**English** | [한국어](ASSETS.ko.md)

NVIDIA firmware, VBIOS/PROM dumps and driver DLLs are not included. Exact sizes and SHA-256 hashes of the required files are in [`unlock/assets.json`](../unlock/assets.json).

Use legally available original inputs and follow the upstream [firmware instructions at the pinned commit](https://github.com/Zagitta/gpu-unlock/tree/0ebdb1c6308b6a2072be5bf04513472942541956/firmware). This case uses the **GA102 / 610.43.03** firmware family. This is **not** an instruction to install Windows driver 610.43.03; the successful Windows case used 617.14.

## Generate with the upstream tools

### Windows (verified 2026-11-06)

Prepare Git, **Python 3.13 or newer**, `tar` (the Windows `bsdtar` extracts `.tar.xz`) and `zstd` on `PATH`. At this pinned commit the generators shell out to `zstd` instead of using Python's tar-zstd support, so Python 3.14 is not required. No WSL, `make`, `sudo` or DKMS is involved.

Run in a new working directory. These commands download inputs and generate assets; they do not install or load any GPU driver.

```powershell
git clone https://github.com/Zagitta/gpu-unlock.git gpu-unlock-firmware-source
cd gpu-unlock-firmware-source
git checkout --detach 0ebdb1c6308b6a2072be5bf04513472942541956
python firmware/fetch_artifacts.py .\inputs
mkdir .\assets.src
tar -xf .\inputs\NVIDIA-kernel-module-source-610.43.03.tar.xz -C .\assets.src
python firmware/generate_v67.py (Resolve-Path .\inputs\nvidia-utils-610.43.03-1-x86_64_v3.pkg.tar.zst) .\assets
python firmware/extract_boot_assets.py .\assets.src\NVIDIA-kernel-module-source-610.43.03 .\assets
```

These four commands are the Windows equivalent of the upstream `make inputs firmware` target, whose recipe uses `rm -rf`, `mkdir -p`, `tar -xf` and `realpath`.

### WSL/Linux

The same outputs come from `make inputs firmware`. The upstream README asks for Python 3.14+, but at this pinned commit the scripts only need a Python 3 that can run them, because `generate_v67.py` calls `zstd` itself; point `PYTHON` at your interpreter.

```sh
git clone https://github.com/Zagitta/gpu-unlock.git gpu-unlock-firmware-source
cd gpu-unlock-firmware-source
git checkout --detach 0ebdb1c6308b6a2072be5bf04513472942541956
make inputs firmware PYTHON=python3.14 INPUTS="$PWD/inputs" ASSETS="$PWD/assets"
```

The upstream `fetch_artifacts.py` checks pinned NVIDIA source and nvidia-utils inputs by SHA-256; generation also verifies output hashes. Copy these five `.bin` files from the generated `assets/` directory into this repository's local `assets/` (or the directory passed as `-Assets`, whose default for `unlock/test-all.ps1` is `analysis/pinned-assets`):

```text
booter_load_ga102.bin
v67-ga102-610.43.03.bin
gsp_ga10x.bin
gsp_boot_ga102.bin
gsp_boot_desc_ga102.bin
```

Review and retain the upstream-generated `NVIDIA-LICENSE` and [firmware/NOTICE.md](https://github.com/Zagitta/gpu-unlock/blob/0ebdb1c6308b6a2072be5bf04513472942541956/firmware/NOTICE.md). The 2026-11-06 Windows run above generated all five files and every output matched its size and SHA-256 in [`unlock/assets.json`](../unlock/assets.json); `unlock/test-all.ps1 -WithLocalFixtures` re-checks those hashes before replaying. The generated binaries stay local (`.gitignore` covers `assets/`, `*.bin` and `analysis/pinned-assets/`) and are never committed.

Do not substitute similar versions. Both packaging and the UEFI app reject mismatched hashes. Preparation is incomplete if you cannot establish the input source, generation method and license terms.
