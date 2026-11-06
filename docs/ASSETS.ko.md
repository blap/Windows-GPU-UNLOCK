# 실행 펌웨어 준비

[English](ASSETS.en.md) | **한국어**

이 공개본에는 NVIDIA 펌웨어, VBIOS/PROM 덤프, 드라이버 DLL을 넣지 않습니다. 필요한 파일의 정확한 크기·SHA-256은 [unlock/assets.json](../unlock/assets.json)에 있습니다.

상위 코어의 [고정 커밋 firmware 안내](https://github.com/Zagitta/gpu-unlock/tree/0ebdb1c6308b6a2072be5bf04513472942541956/firmware)를 따라 합법적으로 이용할 수 있는 원본에서 추출·생성합니다. 이번 사례의 펌웨어 계열은 **GA102 / 610.43.03**입니다. 이것은 Windows에 설치할 드라이버 버전 지시가 아닙니다. 실제 Windows 드라이버는 617.14로 성공했습니다.

## 상위 도구로 생성

### Windows (2026-11-06 검증)

Git, **Python 3.13 이상**, `tar`(Windows 내장 `bsdtar`는 `.tar.xz`를 풀 수 있음), 그리고 `PATH`에 `zstd`를 준비합니다. 이 고정 커밋의 생성 스크립트는 Python의 tar-zstd 지원 대신 외부 `zstd`를 호출하므로 Python 3.14가 필요하지 않습니다. WSL, `make`, `sudo`, DKMS는 필요하지 않습니다.

새 작업 디렉터리에서 실행합니다. 아래 명령은 원본을 내려받아 자산을 생성하며 어떤 GPU 드라이버도 설치하거나 로드하지 않습니다.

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

이 네 명령은 상위 `make inputs firmware` 대상의 Windows 대응입니다. 원본 Makefile 레시피는 `rm -rf`, `mkdir -p`, `tar -xf`, `realpath`를 사용합니다.

### WSL/Linux

같은 결과를 `make inputs firmware`로 만들 수 있습니다. 상위 README는 Python 3.14 이상을 요구하지만, 이 고정 커밋의 스크립트는 `generate_v67.py`가 `zstd`를 직접 호출하므로 실행 가능한 Python 3이면 충분합니다. `PYTHON`에 사용할 인터프리터를 지정하세요.

```sh
git clone https://github.com/Zagitta/gpu-unlock.git gpu-unlock-firmware-source
cd gpu-unlock-firmware-source
git checkout --detach 0ebdb1c6308b6a2072be5bf04513472942541956
make inputs firmware PYTHON=python3.14 INPUTS="$PWD/inputs" ASSETS="$PWD/assets"
```

상위 `fetch_artifacts.py`는 고정 NVIDIA 소스와 nvidia-utils 입력을 SHA-256으로 검증하고, 생성 스크립트가 출력 해시도 검사합니다. 생성한 `assets/`의 아래 5개 `.bin`을 Windows GPU UNLOCK의 로컬 `assets/`(또는 `-Assets`로 지정한 디렉터리, `unlock/test-all.ps1` 기본값은 `analysis/pinned-assets`)로 복사합니다. 상위에서 생성하는 `NVIDIA-LICENSE`와 [firmware/NOTICE.md](https://github.com/Zagitta/gpu-unlock/blob/0ebdb1c6308b6a2072be5bf04513472942541956/firmware/NOTICE.md)도 확인·보관하세요. 2026-11-06 Windows 실행에서 5개 파일을 모두 생성했고 모든 출력이 [`unlock/assets.json`](../unlock/assets.json)의 크기·SHA-256과 일치했습니다. `unlock/test-all.ps1 -WithLocalFixtures`는 재생 전에 이 해시를 다시 검사합니다. 생성된 바이너리는 로컬에만 두며(`.gitignore`가 `assets/`, `*.bin`, `analysis/pinned-assets/`를 포함) 커밋하지 않습니다.

로컬 `assets/` 디렉터리에 다음 5개를 준비합니다.

```text
booter_load_ga102.bin
v67-ga102-610.43.03.bin
gsp_ga10x.bin
gsp_boot_ga102.bin
gsp_boot_desc_ga102.bin
```

버전이 비슷해도 대체하지 않습니다. 패키징 도구와 UEFI 앱은 해시가 다른 파일을 거부합니다. 원본 취득과 생성 방법·라이선스를 확인할 수 없다면 실행 준비가 완료된 것이 아닙니다.
