# GA107 (10de:25ec) dual-boot toolkit

Ferramentas para tentar o unlock de tensor cores do `gpu-unlock` numa
**RTX 3050 6GB Laptop (GA107, `10de:25ec`)** em dual boot com Windows 11.

> **Escopo real.** O caminho validado é **Linux**. O port Windows do projeto
> não suporta notebook/híbrido (está marcado como "Unverified" no upstream), e
> não existe relato de sucesso nessa classe de máquina. Os arquivos em
> `windows/` são preparação/diagnóstico/recovery, não um unlock para Windows.

## Máquina alvo (verificada em 2026-11-04)

| Item | Valor |
|---|---|
| Modelo | Lenovo `83KH` / board `LNVNB161216` |
| CPU | Intel Core i5-13450HX |
| GPU | RTX 3050 6GB Laptop, `10de:25ec`, subsys `17aa:3d06` |
| Driver Windows | 32.0.16.1742 |
| BIOS | `NECN53WW` |
| Disco 0 | "SSD 1TB" — D: (`Backup`, NTFS) + E: (1 GB) |
| Disco 1 | Lexar NM620 — ESP 200 MB + C: + recovery |
| Firmware | UEFI, Secure Boot ligado, VBS/hypervisor presente |
| Vídeo | iGPU Intel em `CM_PROB_PHANTOM`; a dGPU é a única saída |

O caso confirmado mais próximo é um Dell G15 5530 com o **mesmo** `10de:25ec`
(issue #111 do Zagitta). O seu board nunca foi validado: trate como primeira
tentativa.

## Arquivos

```
ga107-dual-boot/
  README.md                        este arquivo
  GUIA-DUALBOOT-GA107.md           passo a passo completo
  GUIA-PREFLIGHT-GA107.md          boot do diagnóstico UEFI read-only e REPORT.TXT
  GUIA-EXPERIMENTAL-GA107.md       perfil de escrita opt-in, riscos e recuperação
  patches/ga107-25ec.patch         patch GA107 para o Zagitta/gpu-unlock
  scripts/build-gpu-unlock.sh      instala deps, clona, aplica patch, builda e instala
  scripts/configure-grub.sh        adiciona a cmdline no GRUB (com backup)
  scripts/preflight-ubuntu.sh      checagens antes do build
  scripts/verify-unlock.sh         checagens depois do boot
  scripts/benchmark-unlock.py      GEMM FP16/BF16/TF32 com comparacao de baseline
  scripts/rollback-ubuntu.sh       remove tudo e restaura a cmdline
  windows/preflight-windows.ps1    inventario e avisos (read-only)
  windows/shrink-plan.ps1          diz se o shrink de D: e possivel (read-only)
  windows/boot-to-firmware.ps1     reinicia para a BIOS/UEFI
```

Os scripts Linux assumem Debian/Ubuntu. Nenhum deles roda sozinho no Windows;
`preflight-windows.ps1` e `shrink-plan.ps1` não alteram nada.

## Ordem de uso

1. `windows/preflight-windows.ps1` (PowerShell normal).
2. `windows/shrink-plan.ps1` (PowerShell **como admin**) — confirme que 150 GB
   cabem no D:.
3. BitLocker: guarde a recovery key; `powercfg /h off` (admin).
4. Encolha o D: pelo Gerenciamento de Disco. Não crie volume no espaço livre.
5. Instale o Ubuntu 26.04.1 no espaço livre, reaproveitando a ESP do disco do
   Windows **sem formatar**. Detalhes no guia.
6. No Ubuntu: `scripts/preflight-ubuntu.sh`.
7. No Ubuntu: `scripts/build-gpu-unlock.sh --configure`.
8. Reinicie para enrollar a MOK (se Secure Boot estiver ligado).
9. Desligue, tire o carregador, segure power 30 s, ligue.
10. `scripts/verify-unlock.sh` e `scripts/benchmark-unlock.py --json stock.json`.
11. Para reverter: `scripts/rollback-ubuntu.sh`.

## Diagnóstico UEFI read-only (sem unlock)

O alvo `GA107-25EC` do projeto Windows-GPU-UNLOCK roda **antes** do Linux e
**só lê**. Ele não arma unlock, não escreve em MMIO/config, não faz DMA, reset
ou FLR, e não libera o driver. Serve para capturar a identidade e o estado frio
desta máquina — os dados que faltam para um perfil de família GA107.

```powershell
cd C:\Users\bruno\Desktop\unlockGPU\unlock
.\build.ps1 -Gpu GA107-25EC `
  -Clang '.\tools\clang-gcc.cmd' `
  -LldLink 'C:/Program Files/Microsoft Visual Studio/18/Community/VC/Tools/Llvm/x64/bin/lld-link.exe'

.\test-all.ps1 -Gpu GA107-25EC -Clang '.\tools\clang-gcc.cmd' `
  -VcVars 'C:/Program Files/Microsoft Visual Studio/18/Community/VC/Auxiliary/Build/vcvars64.bat'
```

`tools\clang-gcc.cmd` só existe porque esta máquina não tem mais um `clang.exe`
no PATH: ele chama o `clang-cl.exe` do Visual Studio com
`--driver-mode=gcc`. Se o seu LLVM tiver `clang.exe` e `lld-link.exe`,
passe esses caminhos diretamente.

Saída: `build/ga107/RTX3050-6GB-LAPTOP-PREFLIGHT.EFI` (+ `.map`,
`pe-verification.json`, `build-manifest.json`) e
`build/tests/ga107/test-results-ga107.json`.

Para executar no notebook:

1. Formate um pendrive em FAT32 e copie o `.EFI` para
   `\EFI\BOOT\BOOTX64.EFI` (ou use o firmware para escolher o arquivo).
2. Com o carregador desconectado, ligue e entre no menu de boot do firmware
   (`F12`); escolha o pendrive.
3. O app grava `\GA107-PREFLIGHT\RUNnn\REPORT.TXT` no próprio pendrive e volta
   ao firmware. Ele não altera a VBIOS nem o Windows. O binário não é assinado:
   com Secure Boot ligado o firmware recusa executá-lo — desligue o Secure Boot
   temporariamente (suspenda o BitLocker antes) e reative depois.
4. Envie o `REPORT.TXT` de volta. Ele contém chip revision, memória, SS0/SS1,
   PLM, GFW, WPR2_HI, straps do PMC/GSP, BAR0, estado do ReBAR derivado, link
   PCIe (velocidade/largura), hash SHA-256 da PROM, inventário de controladores
   de vídeo com presença da iGPU, BDF do GOP que desenha o painel e estado do
   Secure Boot. O bloco de fuses não é lido de propósito (leitura sem clock pode
   travar a GPU antes de gravar o relatório).

Passo a passo completo (pendrive, BIOS, BitLocker, o que cada linha do
relatório significa e o que enviar): [GUIA-PREFLIGHT-GA107.md](GUIA-PREFLIGHT-GA107.md).

O artefato padrão continua sem caminho de escrita: os defines de unlock
experimental e de write-test são rejeitados no build padrão, e o perfil opt-in
só é habilitado com o switch explícito abaixo.

## Perfil experimental de escrita (opt-in, hardware não testado)

Existe um alvo experimental que compila o caminho de escrita para este
`10de:25ec`. Ele **não** é o padrão, exige Secure Boot desligado, PROM pinada,
assets `610.43.03` e confirmação manual `U`:

```powershell
cd C:\Users\bruno\Desktop\unlockGPU\unlock
.\build.ps1 -Gpu GA107-25EC -ExperimentalGA107 `
  -StockProfile entryLatchedSs1Full `
  -Clang '.\tools\clang-gcc.cmd' `
  -LldLink 'C:/Program Files/Microsoft Visual Studio/18/Community/VC/Tools/Llvm/x64/bin/lld-link.exe'
```

Políticas: `entryLatchedSs1Preserve` (não escreve `SS1`) ou
`entryLatchedSs1Full` (`SS1`→`0x8` com uma escrita guardada); ambas usam
`SS0=0x88888888` e travam o par `SS0`/`SS1` da entrada. Saída em
`build/ga107-experimental/<perfil>/RTX3050-EXPERIMENTAL-<perfil>.EFI`.

> **Não foi executado em hardware.** Os testes host usam o PROM real da RUN06
> com toda a E/S simulada; não provam que o silício aceita a transação. Os
> assets são do GA102/GA10x e a compatibilidade com o GA107 não foi verificada.
> O painel está na dGPU (sem fallback de iGPU), então o release do driver pode
> apagar a tela. O efeito é volátil e a persistência no Windows é desconhecida.
> Leia [GUIA-EXPERIMENTAL-GA107.md](GUIA-EXPERIMENTAL-GA107.md) antes de
> considerar rodar; sem aceitar esses riscos, use o diagnóstico read-only ou a
> rota Linux.

## O que esperar

No `25ec` (80 W) os relatos medem:

| GEMM 8192^3, FP32 acc | Stock | Unlocked |
|---|---:|---:|
| FP16 | ~18.5 TF | ~29 TF (+57%) |
| BF16 | ~18.5 TF | ~32 TF (+73%) |
| TF32 | ~9.4 TF | ~15.6 TF (+66%) |
| FP32 (controle) | ~5.2 TF | ~5.2 TF (0%) |

Não é 2x em tudo: decode de LLM, INT8/FP8 e jogos não mudam.

## Avisos

- A dGPU é a única saída de vídeo desta máquina. Se o unlock falhar no boot, a
  tela fica preta e não há iGPU para fallback. Tenha pendrive live e saiba
  editar o GRUB (`e`).
- Desligar o Secure Boot com BitLocker ativo pede a recovery key no próximo
  boot do Windows. A recomendação é manter Secure Boot ligado + MOK.
- Atualização de BIOS pode mudar os descritores FWSEC que o módulo valida.
- O unlock é volátil: volta ao stock em power cycle. Nada é gravado na VBIOS.

## Fontes

- https://github.com/Zagitta/gpu-unlock/issues/111
- https://github.com/Zagitta/gpu-unlock/issues/246
- https://github.com/Zagitta/gpu-unlock/pull/231
- https://github.com/Zagitta/gpu-unlock/pull/222
- https://github.com/windows-GPU-UNLOCK/Windows-GPU-UNLOCK/blob/main/docs/COMPATIBILITY.en.md
