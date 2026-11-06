# Dual boot + unlock GA107 (`10de:25ec`) — guia completo

Alvo: **Lenovo 83KH, i5-13450HX, RTX 3050 6GB Laptop (`10de:25ec`, GA107)**,
Windows 11 Pro + Ubuntu 26.04.1 LTS, Secure Boot ligado, iGPU Intel desabilitada.

Resultado esperado: FP16/BF16/TF32 com acumulação FP32 em taxa cheia
(~+57% a +73% em GEMM 8192^3 no relato do mesmo `25ec`). FP32, INT8, FP8 e
decode de LLM não mudam.

> Isto é pesquisa de hardware, não instalação suportada. O board nunca foi
> validado; o caso confirmado mais próximo é um Dell G15 5530 com o mesmo ID.
> Leia a seção **Riscos** antes de começar. Nada aqui grava na VBIOS: o efeito
> é volátil e volta ao stock em power cycle.

---

## Visão geral

```
Windows: backup + BitLocker + shrink do D: (150 GB)
   |
BIOS/UEFI: Secure Boot ligado (recomendado) + boot pelo pendrive
   |
Ubuntu 26.04.1: instalar no espaço livre, ESP existente sem formatar
   |
Driver NVIDIA open + patch GA107 + make deb + initramfs
   |
MOK + cmdline (gpu_unlock.targets=all + NVreg_DynamicPowerManagement=0x00)
   |
cold power cycle -> verify-unlock.sh -> benchmark-unlock.py
```

Tempo estimado: 2 a 3 horas, a maior parte em downloads.

---

## Fase 1 — Backup e preparação do Windows

### 1.1 Chave do BitLocker

Abra **PowerShell como administrador**:

```powershell
manage-bde -status C:
manage-bde -protectors -get C:
```

Se `ProtectionStatus` for `On`, guarde a recovery key (também disponível em
account.microsoft.com/devices/recoverykey). Mantendo o Secure Boot ligado você
não deve precisar dela, mas sem a chave um imprevisto custa caro.

### 1.2 Fast Startup e hibernação

```powershell
powercfg /h off
```

Sem isso o NTFS fica "sujo" e o `os-prober`/GRUB pode não enxergar o Windows.

### 1.3 Diagnóstico do plano

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\windows\preflight-windows.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File .\windows\shrink-plan.ps1 -DriveLetter D -TargetGB 150
```

O segundo precisa de admin para consultar o limite real do NTFS. Nenhum dos
dois altera nada.

### 1.4 Liberar espaço

O plano usa o **disco 0** ("SSD 1TB", onde está o D: `Backup`), não o C:.

Gerenciamento de Disco (Win+X) → botão direito em **D:** → *Diminuir volume* →
**153600 MB**. Se o Windows limitar, rode `defrag D: /X` como admin e tente
120 GB. **Não crie volume** no espaço não alocado.

Checkpoint: deve aparecer "Espaço não alocado" de ~150 GB no disco 0.

---

## Fase 2 — Pendrive e BIOS

1. Baixe **Ubuntu 26.04.1 LTS Desktop** (a combinação dos relatos: kernel
   7.0.0-38, driver 595.99.02 open).
2. Grave com Rufus em modo **GPT/UEFI**. Não aceite "desligar Secure Boot" no
   Rufus.
3. Na Lenovo: **F2** entra na BIOS, **F12** no boot menu (se F2 falhar, use o
   botão Novo com a máquina desligada).
4. Mantenha **UEFI** e **Secure Boot ligado**. O Ubuntu assina shim/GRUB, e o
   módulo do unlock entra por MOK.
5. Boot pelo pendrive via F12.

Se você preferir desligar o Secure Boot, **suspenda o BitLocker antes**:

```powershell
manage-bde -protectors -disable C: -rebootcount 2
```

---

## Fase 3 — Instalar o Ubuntu

No instalador, escolha **"Instalação manual" / "Something else"**.

Identifique os discos por tamanho e modelo, nunca pela ordem:

```sh
lsblk -o NAME,SIZE,MODEL,PARTTYPENAME
```

- Disco com `200M` + `952,8G` + `840M` → **Windows** (Lexar). Não toque.
- Disco com `952,87G` + `1G` + espaço livre → **destino**.

Crie:

| Ponto de montagem | Tamanho | Tipo | Formatar? |
|---|---|---|---|
| `/` | ~135 GB do espaço livre | ext4 | sim |
| swap | 16 GB (opcional) | swap | sim |
| `/boot/efi` | ESP de 200 MB existente | efi | **NÃO** |

Em **"Dispositivo para instalação do gerenciador de boot"**, selecione o
**disco do Windows** (o que contém a ESP). Este é o erro que mais quebra dual
boot.

Checkpoint: o instalador não pode propor formatar nenhuma partição NTFS.

### 3.1 Primeiro boot no Ubuntu

```sh
sudo apt update
sudo apt install os-prober
sudo sed -i 's/^GRUB_DISABLE_OS_PROBER=.*/GRUB_DISABLE_OS_PROBER=false/' /etc/default/grub
sudo update-grub
sudo efibootmgr -v
```

Confirme entradas `ubuntu` e `Windows Boot Manager`. Se o `sed` não encontrar a
linha, adicione `GRUB_DISABLE_OS_PROBER=false` ao `/etc/default/grub`.

---

## Fase 4 — Driver NVIDIA

```sh
sudo ubuntu-drivers install
# ou, para usar o flavor open dos relatos:
sudo apt install nvidia-driver-595-open
sudo reboot
```

Depois do reboot:

```sh
nvidia-smi
```

A versão do driver não precisa casar com a 610.43.03: ela só é usada para
extrair firmware durante o build.

Checkpoint: `nvidia-smi` mostra a RTX 3050 e o driver carregado.

---

## Fase 5 — Patch GA107 e instalação

Copie a pasta `ga107-dual-boot` para o Ubuntu (pendrive, `scp` ou clone do seu
fork). Depois:

```sh
cd ga107-dual-boot
chmod +x scripts/*.sh
./scripts/preflight-ubuntu.sh
```

O patch é `patches/ga107-25ec.patch`. Ele adiciona exatamente:

```c
#define GA107(id) { id, 0x177, &ga10x }
...
	GA107(0x25ec),
```

O `main` do Zagitta não tem GA107; sem isso o módulo ignora a placa e o log
mostra `no supported card` (ou nada).

Build e instalação automatizados:

```sh
./scripts/build-gpu-unlock.sh --configure
```

O que ele faz:

1. instala `git build-essential dkms libelf-dev linux-headers-$(uname -r)
   python3 zstd debhelper dh-sequence-dkms dpkg-dev fakeroot xz-utils`;
2. clona `https://github.com/Zagitta/gpu-unlock` em `~/src/gpu-unlock` (se já
   existir, reutiliza);
3. aplica o patch (idempotente);
4. roda `make deb` — baixa ~2 a 3 GB de inputs do driver 610.43.03 em
   `~/.cache/gpu-unlock`;
5. instala os dois `.deb` e chama `configure-grub.sh`.

Se preferir manual:

```sh
git clone https://github.com/Zagitta/gpu-unlock.git
cd gpu-unlock
git apply /caminho/ga107-dual-boot/patches/ga107-25ec.patch
make deb
sudo apt install ./build/deb/gpu-unlock-dkms_*.deb ./build/deb/gpu-unlock-firmware_*.deb
```

Checkpoints:

```sh
grep -n 'GA107' kernel/gpu_unlock/recipes.c
dkms status | grep -i gpu-unlock
modinfo gpu_unlock | grep -E 'signer|sig_id'
```

---

## Fase 6 — Secure Boot (MOK) e cmdline

### 6.1 MOK (somente com Secure Boot ligado)

O DKMS assina o módulo com a chave da máquina. Enrole a chave:

```sh
sudo mokutil --import /var/lib/shim-signed/mok/MOK.der
sudo reboot
```

Na tela azul do shim: **Enroll MOK** → **Continue** → senha → **Reboot**.

```sh
mokutil --list-enrolled | grep -i -A2 'CN'
```

Se `/var/lib/shim-signed/mok/MOK.der` não existir:

```sh
sudo update-secureboot-policy --enroll-key
```

### 6.2 Cmdline

`scripts/configure-grub.sh` já faz isso (com backup). Manualmente, em
`/etc/default/grub`:

```
GRUB_CMDLINE_LINUX_DEFAULT="quiet splash gpu_unlock.targets=all nvidia.NVreg_DynamicPowerManagement=0x00"
```

```sh
sudo update-grub
```

Os **dois** parâmetros importam: sem `NVreg_DynamicPowerManagement=0x00` o
GSP-RM religa os seletores em runtime D3 e o módulo loga `unlocked` sem ganho
algum. Em `modprobe.d` não funciona para o `nvidia` carregado do initramfs.

### 6.3 Initramfs

O módulo precisa rodar antes do `nvidia` no initramfs:

```sh
lsinitramfs /boot/initrd.img-$(uname -r) | grep -i gpu
```

Se não aparecer nada, crie `/etc/initramfs-tools/hooks/gpu-unlock`:

```sh
#!/bin/sh
PREREQ=""
prereqs() { echo "$PREREQ"; }
case "$1" in prereqs) prereqs; exit 0 ;; esac
. /usr/share/initramfs-tools/hook-functions
manual_add_modules gpu_unlock
```

```sh
sudo chmod +x /etc/initramfs-tools/hooks/gpu-unlock
sudo update-initramfs -u -k all
```

---

## Fase 7 — Cold boot e verificação

```sh
sudo poweroff
```

Com a máquina desligada: **tire o carregador, segure o power por 30 s**, ligue
na tomada. Em notebook a bateria mantém a dGPU alimentada e o reset de
registradores não acontece num shutdown normal.

```sh
./scripts/verify-unlock.sh
```

Log esperado:

```
gpu_unlock: stage=gfw plm=0xffffff8f ss0=0x... ss1=0x...
gpu_unlock: stage=host ss0=0x88888888 ss1=0x8 plm_feat=0xffffffff
gpu_unlock: stage=flr ... ss0=0x88888888 ss1=0x8 plm=0xffffffff
gpu_unlock: unlocked
```

Diagnóstico:

| Sintoma | Causa provável |
|---|---|
| nenhuma linha `gpu_unlock` | módulo fora do initramfs ou rejeitado por assinatura (`dmesg \| grep -i "key was rejected"`) |
| `no supported card` | patch não aplicado / ID errado |
| `unlocked` mas benchmark igual | runtime D3, power cap ou benchmark errado |
| tela preta | veja **Recuperação** |

---

## Fase 8 — Benchmark

Na tomada e com perfil de performance:

```sh
powerprofilesctl set performance
pip install torch --index-url https://download.pytorch.org/whl/cu130

# baseline antes do unlock (se você ainda tiver stock, rode primeiro)
./scripts/benchmark-unlock.py --json stock.json

# depois do unlock, compare com o baseline
./scripts/benchmark-unlock.py --baseline stock.json --json unlocked.json
```

O script usa GEMM denso `8192^3`, acumulação FP32, mediana de 20 iterações,
com aquecimento, e imprime FP16/BF16/TF32. Referência no mesmo `25ec` a 80 W:
FP16 ~18,5 → ~29 TF; BF16 ~18,5 → ~32 TF; TF32 ~9,4 → ~15,6 TF; FP32 fica
igual.

Teste suspend/resume:

```sh
systemctl suspend
# ao voltar:
./scripts/verify-unlock.sh
```

O módulo reaplica o unlock no resume (`resume=1` por padrão), mas em D3cold
híbrido isso pode não acontecer.

---

## Fase 9 — Rollback

```sh
sudo ./scripts/rollback-ubuntu.sh
```

Ele remove os pacotes, o hook manual e os parâmetros do GRUB, e regenera o
initramfs. Se quiser remover o Ubuntu inteiro, o Windows continua bootável pelo
F12 → Windows Boot Manager.

---

## Recuperação

**Se o boot travar ou a tela ficar preta:**

1. No menu do GRUB tecle **e**.
2. Apague `gpu_unlock.targets=all` e `nvidia.NVreg_DynamicPowerManagement=0x00`.
3. Ctrl+X para bootar.
4. Entre e rode `sudo ./scripts/rollback-ubuntu.sh`.

Se o GRUB não aparecer: **F12** → Windows Boot Manager, ou pendrive live do
Ubuntu. No live:

```sh
sudo mount /dev/nvmeXnYpZ /mnt      # sua raiz ext4
sudo mount /dev/nvmeAp1 /mnt/boot/efi
for d in dev proc sys; do sudo mount --bind /$d /mnt/$d; done
sudo chroot /mnt
# editar /etc/default/grub e/ou remover o pacote
update-grub
update-initramfs -u -k all
```

---

## Riscos específicos desta máquina

- **Saída de vídeo única.** A iGPU está `CM_PROB_PHANTOM`; a 3050 dirige o
  painel. Se o unlock falhar no meio, não há iGPU para fallback. Pendrive live
  é obrigatório.
- **Board não validado.** Mesmo silício/ID do Dell G15 5530, mas board, VBIOS e
  firmware diferentes. O módulo valida os descritores FWSEC antes de escrever;
  se não reconhecer, recusa.
- **BitLocker.** Desligar Secure Boot com BitLocker ativo pede recovery key.
  Mantenha Secure Boot ligado + MOK.
- **BIOS `NECN53WW`.** Atualização de BIOS pode mudar os descritores que o
  módulo valida. Guarde a versão que funcionou.
- **Power limit.** O ganho de 2x é taxa de issue; em 80 W o GEMM real ganha
  +57% a +73%. Não espere 2x em aplicação.
- **Windows Update / boot order.** Atualizações podem reordenar entradas UEFI;
  confira `efibootmgr` e o F12.
- **RTC.** Ubuntu usa UTC e Windows hora local; se o relógio pular, rode
  `timedatectl set-local-rtc 1` no Ubuntu (ou ajuste o registro no Windows).

---

## Referências

- Issue do `25ec`: https://github.com/Zagitta/gpu-unlock/issues/111
- Relato GA107 com D3: https://github.com/Zagitta/gpu-unlock/issues/246
- PR com os 27 IDs GA107: https://github.com/Zagitta/gpu-unlock/pull/231
- Hook initramfs-tools: https://github.com/Zagitta/gpu-unlock/pull/222
- Port Windows (sem suporte a notebook): https://github.com/windows-GPU-UNLOCK/Windows-GPU-UNLOCK
