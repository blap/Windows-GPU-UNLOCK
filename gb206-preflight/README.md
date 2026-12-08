# GB206 preflight — RTX 5060 Ti 16GB (somente diagnóstico, read-only)

**Português** | alvo deste guia: o desktop com **NVIDIA GeForce RTX 5060 Ti 16GB**
(Blackwell **GB206**, `10de:2d04`, subsystem `1462:5351` — MSI, rev A1, BDF `01:00.0`),
iGPU AMD `1002:164e`, driver 621.01 / CUDA 13.5, Windows 11, VS 18 Community com LLVM.

## O que este alvo é — e o que NÃO é

- **É** um preflight UEFI **read-only**: captura identidade PCI, BAR0/ReBAR, link PCIe,
  topologia de displays, Secure Boot, tabelas ACPI/SMBIOS, EDID, dump de config space,
  inventário PCI e os straps PMC BOOT_0/1, gravando tudo em `REPORT.TXT` + arquivos `.BIN`
  no pendrive. **Nunca escreve** em registradores da GPU, nunca faz DMA, reset (FLR),
  não toma ownership e não libera driver. O binário não contém caminho de unlock.
- **NÃO é** um unlock. **Não existe caminho de unlock para Blackwell/RTX 50** e nenhum
  está planejado aqui:
  - O upstream [Zagitta/gpu-unlock](https://github.com/Zagitta/gpu-unlock) marca
    Blackwell como **"Not supported"**; o FAQ diz *"Not supported and unlikely to happen"*.
  - A [issue #83](https://github.com/Zagitta/gpu-unlock/issues/83) explica o motivo técnico:
    o boot do Blackwell usa um chip **RISC-V criptografado**; as técnicas das gerações
    anteriores (FWSEC/GA10x, assets 610.43.03) não se aplicam.
  - No repositório online deste projeto, a única referência à 5060 Ti é a
    [issue #274](https://github.com/windows-GPU-UNLOCK/Windows-GPU-UNLOCK/issues/274):
    inventário de uma variante MSI irmã (`1462:5354`) com `can_unlock: false` e
    **nenhum dado pré-boot**. O `REPORT.TXT` deste preflight é exatamente o dado que
    falta lá (Secure Boot, BAR/ReBAR, PROM quando opt-in, cold state).

## Restrições de segurança Blackwell (diferenças vs. GA107)

- **MMIO mínima**: só `PMC BOOT_0` (`0x0`) e `BOOT_1` (`0x4`) são lidos. Os offsets
  Ampere (seletores `0x8238xx`, GFW `0x1fa7xx`, WPR2 `0x1fa8xx`, memória `0x1183a4`,
  VGA `0x625f04`) **não são lidos** — não verificados em Blackwell; uma leitura sem
  clock pode travar a GPU antes do flush do relatório. Sem `LayoutEstimate`.
- **PROM opt-in**: a janela `BAR0+0x300000` (1 MiB) não é verificada em Blackwell.
  O build padrão **pula** a captura PROM antes de qualquer leitura. Para opt-in:
  `-BlackwellPromCapture` (define `GU_GB206_PROM_CAPTURE`). Mesmo assim é só leitura
  + hash, sem pin de hash esperado.
- **Capability chain**: `GuCheckConfig` rejeita capability IDs desconhecidos. Se o
  firmware Blackwell expuser algo novo, o preflight **aborta com segurança** (nada é
  escrito) e o dump de config fica no relatório.
- Guards de compilação proíbem **qualquer** define experimental/write-test com GB206.

## Build (Windows, VS 18)

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\unlock\build.ps1 `
  -Gpu GB206-2D04 `
  -Clang 'C:/Program Files/Microsoft Visual Studio/18/Community/VC/Tools/Llvm/x64/bin/clang.exe' `
  -LldLink 'C:/Program Files/Microsoft Visual Studio/18/Community/VC/Tools/Llvm/x64/bin/lld-link.exe'
```

Saída: `unlock/build/gb206/RTX5060TI-PREFLIGHT.EFI` (+ `.map`, `pe-verification.json`,
`build-manifest.json` com `Mode=gb206-diagnostic-preflight-only`, `CanArm=false`,
`HardwareTested=false`).

Testes host (mocks, sem GPU):

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\unlock\test-all.ps1 `
  -Gpu GB206-2D04 `
  -Clang 'C:/Program Files/Microsoft Visual Studio/18/Community/VC/Tools/Llvm/x64/bin/clang.exe'
```

## Procedimento no pendrive (manual — requer boot UEFI real)

1. Pendrive **FAT32**; copie o EFI para `\EFI\BOOT\BOOTX64.EFI`.
2. **Desative Secure Boot** na UEFI (o binário não é assinado) e **suspenda o
   BitLocker** antes de reiniciar (mudança de boot pode disparar recovery).
3. Boot pelo pendrive (menu de boot da placa-mãe). O app cria `\GB206-PREFLIGHT\RUNxx\`
   com `REPORT.TXT`, `CONFIG.BIN`, `PCI.BIN`, `MMIO.BIN`, `ACPI.BIN`, `SMBIOS.BIN`,
   `EDID.BIN` (e `PROM.BIN` apenas no build opt-in) e volta ao firmware.
4. Guarde o diretório `RUNxx` inteiro. É seguro repetir; cada boot cria um novo RUN.

**Riscos**: mesmo read-only, leituras de MMIO em silício não verificado podem, em
teoria, travar a GPU (por isso a allowlist mínima). O pior caso esperado é um hang
que exige power cycle; nenhuma escrita é emitida. **Este preflight nunca foi
executado em silício GB206** — apenas em mocks host. `HardwareTested=false`.

## O que enviar de volta

`REPORT.TXT` + todos os `.BIN` do RUN, versão do driver, modelo exato da placa e
subsystem (`lspci`/GPU-Z), estado do Secure Boot e se o ReBAR está ativo na UEFI.
Isso complementa a issue #274 com os dados pré-boot que faltam.

## Benchmark stock (Windows, sem unlock)

O benchmark GEMM mede o desempenho **stock** da placa (nenhum unlock):

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\benchmark\build.ps1 `
  -Card 5060ti -CudaRoot 'C:/Program Files/NVIDIA GPU Computing Toolkit/CUDA/v13.5' `
  -AllowUnsupportedCompiler
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\benchmark\run-benchmark.ps1 -Card 5060ti
```

Blackwell exige `sm_120` → CUDA 13.x externo; os pacotes pinados 12.6 do `setup.ps1`
não servem (o build recusa explicitamente). Resultados em `benchmark/results/`.