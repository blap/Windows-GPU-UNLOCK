# GA107 — boot do diagnóstico e leitura do REPORT.TXT

Guia operacional para rodar `RTX3050-6GB-LAPTOP-PREFLIGHT.EFI` numa
**RTX 3050 6GB Laptop (GA107, `10de:25ec`)** e devolver o relatório.

O app é **somente leitura**: não escreve em MMIO/config, não faz DMA, reset,
FLR nem libera o driver. Ele grava `REPORT.TXT` e, em `RUNnn/`, até sete
binários: `PROM.BIN` (janela de 1 MiB da PROM), `ACPI.BIN`, `SMBIOS.BIN`,
`EDID.BIN`, `CONFIG.BIN` (4 KiB de config space), `PCI.BIN` e `MMIO.BIN`
(allowlist fixa). Depois devolve o controle ao firmware.

> O binário não é assinado. Com Secure Boot ligado o firmware recusa
> executá-lo — não há como contornar isso a partir do app. Ou você desliga o
> Secure Boot temporariamente, ou faz enroll do hash do `.EFI` nas chaves do
> firmware (opcional, mais trabalhoso). O app apenas registra o estado do
> Secure Boot no relatório.

## 1. Antes de sair do Windows

### 1.1 Confirme o binário

```powershell
Get-FileHash 'C:\Users\bruno\Desktop\unlockGPU\unlock\build\ga107\RTX3050-6GB-LAPTOP-PREFLIGHT.EFI' -Algorithm SHA256
```

Esperado: `CFAF53BEBC3E162F10D191A984D08977E41EB1CB53232EB128049FC3A52127AD`
(67.072 bytes). Se o hash não bater, recompile com `build.ps1 -Gpu GA107-25EC`
antes de continuar. (O hash muda a cada mudança de código; o valor acima é
apenas a referência do build em que a captura ampliada entrou.)

### 1.2 BitLocker

Se o BitLocker estiver ativo, **guarde a recovery key** e suspenda a proteção
antes de mexer no Secure Boot:

```powershell
manage-bde -status C:
manage-bde -protectors -get C:        # anote/salve a recovery key fora do PC
manage-bde -protectors -disable C: -rebootcount 2
```

`-rebootcount 2` cobre o boot no pendrive e o retorno ao Windows. Depois da
coleta, reative:

```powershell
manage-bde -protectors -enable C:
```

Sem isso, o próximo boot do Windows pode pedir a recovery key.

### 1.3 Estado frio

O alvo é capturar o estado de cold boot (mesmo cenário do unlock no Linux):

```powershell
shutdown /s /f /t 0
```

Desligue, **tire o carregador**, segure o botão power por ~30 s e só então
conecte o pendrive e ligue. Desligar com `shutdown /s` (e não "Reiniciar")
evita herdar o estado quente.

## 2. Preparar o pendrive

O app exige **FAT32** e um volume **USB** (se o `.EFI` estiver no disco
interno, ele recusa e não gera relatório). A pasta `\GA107-PREFLIGHT` precisa
**existir antes do boot** — o app não a cria.

Layout final:

```
X:\
├─ EFI\
│  └─ BOOT\
│     └─ BOOTX64.EFI          <- copie o RTX3050-6GB-LAPTOP-PREFLIGHT.EFI
└─ GA107-PREFLIGHT\           <- pasta vazia (obrigatória)
```

Passos:

1. Formate o pendrive em FAT32. No Explorer o limite é 32 GB; para pendrives
   maiores use `format X: /FS:FAT32 /Q` (admin) ou o Rufus com "FAT32".
2. Crie `X:\EFI\BOOT\` e copie o `.EFI` como `BOOTX64.EFI`.
3. Crie `X:\GA107-PREFLIGHT\` vazia.
4. Opcional, para rastreabilidade: copie também
   `build-manifest.json`, `pe-verification.json` e o `.map` para
   `X:\GA107-PREFLIGHT\BUILD\`. Arquivos extras não atrapalham.

Cada execução cria `\GA107-PREFLIGHT\RUN00`, `RUN01`, ... até `RUN99`.
Pode rodar várias vezes no mesmo pendrive; não precisa apagar entre as runs.

## 3. Desligar o Secure Boot (temporariamente)

1. `shutdown /s /f /t 0`, ligue e entre na BIOS com **F2**.
2. `Security` → `Secure Boot` → `Disabled`.
3. Se existir `Fast Boot`, desative também; confirme que `USB Boot` está
   habilitado.
4. `F10` → salvar e sair.
5. Ligue e abra o menu de boot com **F12**; escolha a entrada **UEFI** do
   pendrive (nome do pendrive ou "EFI USB Device"/"LinhaPUX"). Não escolha
   entrada Legacy/CSM.

## 4. Executar

1. O app abre no console de texto do firmware, cria `RUNnn\REPORT.TXT` e
   escreve linha a linha (com flush a cada linha).
2. A última mensagem esperada é:
   `GA107 read-only diagnostic finished; no writes were attempted. Returning to firmware.`
3. O app retorna sozinho ao firmware/menu de boot. Não há confirmação manual,
   tecla U, nem timeout interativo.
4. Desligue pelo botão power (ou pela opção de desligar do menu do firmware),
   **remova o pendrive** e religue.
5. Entre na BIOS (**F2**) e reative o Secure Boot; salve e saia.
6. No Windows, reative o BitLocker (`manage-bde -protectors -enable C:`).

Tempo típico em tela: poucos segundos. Se a máquina parecer parada, aguarde
~30 s antes de desligar; o relatório já contém tudo até o ponto alcançado.

## 5. Pegar o REPORT.TXT

1. No Windows, abra o pendrive.
2. Copie a pasta `GA107-PREFLIGHT\RUNnn` inteira (ou só `REPORT.TXT`).
   Além de `REPORT.TXT`, ela contém até sete binários — `PROM.BIN`,
   `ACPI.BIN`, `SMBIOS.BIN`, `EDID.BIN`, `CONFIG.BIN`, `PCI.BIN` e
   `MMIO.BIN`; os formatos estão na seção 6.5. Uma captura opcional que
   falhe (sem ACPI, sem EDID, registro ilegível) continua gerando o arquivo
   correspondente, com o tamanho mínimo e o motivo no `REPORT.TXT`.
3. Confira que o arquivo termina com uma linha `FINAL status=...`.
4. Guarde também o hash do `.EFI` usado e a versão do build
   (`build-manifest.json`).

Status final esperado:

```
FINAL status=0x8000000000000006 stage=diagnostic-cold-state attempted=0 driver_release=0 clean=1
```

`0x8000000000000006` é `EFI_NOT_READY` e, aqui, significa **"capturei e voltei
ao firmware"** — não é falha. `attempted=0` e `clean=1` confirmam que nenhuma
tentativa de unlock ocorreu.

## 6. O que cada trecho do REPORT.TXT significa

| Linha | Conteúdo | Por que importa |
|---|---|---|
| `BUILD MODE: GA107 DIAGNOSTIC PREFLIGHT ...` | confirma o alvo compilado | descarta binário trocado |
| `GA107 SecureBoot query: status=... value=... bytes=...` | estado do Secure Boot durante o boot | contexto do firmware |
| `GA107 firmware tables: entries=... acpi_rsdp=... smbios3=...` | quantas configuration tables o firmware expôs | base das capturas ACPI/SMBIOS |
| `GA107 ACPI: tables=... bytes=... entry=XSDP\|RSDP\|none` | RSDP + XSDT/RSDT e tabelas encontradas (até 64 registros, 2 MiB) | mapa ACPI do firmware |
| `GA107 ACPI extras: dsdt=... facs=...` | DSDT/FACS seguidas a partir do FACP | fecha o namespace ACPI |
| `GA107 ACPI file: name=ACPI.BIN bytes=... status=...` | grava a captura ACPI em `RUNnn/ACPI.BIN` | análise offline |
| `GA107 SMBIOS: source=SMBIOS3\|SMBIOS2\|none major=... minor=... structures=... bytes=...` | entrada SMBIOS e tabela caminhada até o fim real | identificação de placa/firmware |
| `GA107 SMBIOS file: name=SMBIOS.BIN bytes=... status=...` | grava a tabela SMBIOS em `RUNnn/SMBIOS.BIN` | análise offline |
| `PCI enumeration ...` / `PCI target matches=1` | o app achou o `10de:25ec` | confirma que a dGPU está visível |
| `GA107 identity: revision=... bar0=... msix_cap=... subsystem=...` | revisão PCI, BAR0 do config, offset do MSI-X, subsystem | identidade fina da placa |
| `config[00]` … `config[f0]` | dump de 256 bytes do PCI config | permite reconstruir o perfil exato |
| `target BDF=... checks=... pm=... pcie=... msi=... msix=...` | barramento/dispositivo/função e offsets das capabilities | topologia PCI |
| `GOP[0] path_status=... route=... framebuffer=... size=...` | topologia de vídeo (painel interno, resolução, framebuffer) | específico de notebook |
| `GOP[0] pci status=... id=... bdf=...` | controlador PCI dono do GOP que desenha o painel | mostra se o painel está na dGPU ou na iGPU |
| `PCI display[0] id=... class=... rev=... bdf=...` | inventário de todo controlador de vídeo exposto pelo firmware | revela a iGPU mesmo quando o Windows a esconde |
| `GA107 iGPU: present in firmware` / `absent from firmware` | presença da Intel na enumeração PCI do firmware | responde se a iGPU está realmente desligada |
| `GA107 PCIe link: max=... current=...` | velocidade/largura máxima negociada e atual (Link Cap/Status) | mostra se o link está treinado em x8 ou degradado |
| `GA107 BAR0: base=... size=... max=... gran=...` | janela real de BAR0 e granularidade | futura checagem de família |
| `GA107 ReBAR: bar0=... vram=... above_4g=... state=...` | indicação derivada do tamanho de BAR0 vs. VRAM | distingue ReBAR off/parcial/completo sem ler capacidade estendida |
| `GA107 config dump: name=CONFIG.BIN bytes=4096 valid=...` | dump dos 4 KiB de config space (para no primeiro erro) | configuração completa da função |
| `GA107 PCI inventory: handles=... recorded=... failed=...` | inventário de todos os `EFI_PCI_IO` do firmware | iGPU, bridges e ordem de enumeração |
| `GA107 PCI file: name=PCI.BIN bytes=... status=...` | grava BDF + identidade + 256 bytes de config de cada função | análise offline |
| `GA107 EDID: records=... bytes=... source=active\|discovered` | EDID ativo (senão descoberto), até 4 blocos de 128–4096 bytes | painel, modos e timings reais |
| `GA107 EDID file: name=EDID.BIN bytes=... status=...` | grava os EDIDs em `RUNnn/EDID.BIN` | análise offline |
| `GA107 MMIO allowlist: entries=19 failed=...` | leitura dos 19 offsets fixos permitidos | estado do GFW/PROM/PMC, travas de MMU e entradas de layout sem varrer MMIO |
| `GA107 MMIO file: name=MMIO.BIN bytes=320 status=...` | grava offset, valor e status de cada leitura | permite ver o que falhou |
| `GA107 layout estimate: fb_mb=... vga=... vga_base=... mmu_plm=... mmu_lo=... mmu_hi=... mmu_valid=... mmu_constrain=... wpr_end=... frts=...` | aritmética de reserva do kernel (`unlock_transaction_layout`) aplicada aos valores capturados | prevê o `frts` real antes de qualquer escrita (ou diz `unavailable`) |
| `GA107 straps: pmc_boot0=... pmc_boot1=... memory=... gsp_hwcfg2=...` | straps do PMC e config do GSP | alternativa segura aos fuses |
| `GA107 fuses: block not probed by design ...` | declara que o bloco de fuses não foi lido | evita stall de engine sem clock |
| `GA107 PROM sha256=...` | hash de 1 MiB da PROM em BAR+0x300000 | identifica a VBIOS sem fixar hash |
| `GA107 PROM[00]=...` até `[30]=...` | primeiros 64 bytes da janela PROM | mostra o formato real do que está mapeado |
| `GA107 PROM image at +0x... bytes=... sha256=...` | cada início `NVGI` achado na janela de 1 MiB, com hash do que sobra | permite casar byte a byte com um dump feito no Windows |
| `GA107 PROM image file: name=PROM.BIN ...` | grava a janela inteira de 1 MiB em `RUNnn/PROM.BIN` | binário para comparação offline |
| `cold state: chip=... plm=... gfw=... WPR2_HI=... SS0=... SS1=...` | estado dos registradores de fuse/selector | base para um perfil GA107 |
| `GA107 cold expected: chip=0xb77000a1 ...` | expectativa da família, não uma exigência | divergência é informação |
| `GA107 CAPTURE chip=... memory=... ss0=... ss1=... plm=... gfw=...` | linha-resumo da captura | a mais importante para análise |
| `CHECK stage=...` | progresso de cada etapa | localiza onde parou, se falhar |
| `FINAL status=...` | resultado final | `0x8000...0006` + `attempted=0` = sucesso |

Valores de referência desta máquina: memória `0x1800` (6 GiB) e subsystem
`0x3d0617aa` (Windows reporta `17aa:3d06`). Chip, SS0, SS1, PLM, GFW e WPR2_HI
**não são fixados** — o objetivo é justamente descobrir os valores reais.

### 6.1 iGPU e rota do painel

O Windows desta máquina reporta a Intel UHD (`8086:a78b`, barramento 0,
dispositivo 2, função 0) como `CM_PROB_PHANTOM`: o driver está instalado, mas o
firmware não expõe o dispositivo no boot. A captura responde a mesma pergunta
pelo lado do firmware:

- `GA107 iGPU: present in firmware` → a Intel existe no barramento PCI; nesse
  caso um modo híbrido está ativo e o Windows deveria enumerá-la.
- `GA107 iGPU: absent from firmware` → a iGPU está desligada/oculta pelo BIOS
  (modo "discrete only" ou equivalente). Reativar exige mudar essa opção no
  setup do firmware; não é um problema de driver do Windows.
- `GOP[n] pci id=...` mostra qual controlador desenha o painel. Se o GOP vier
  da NVIDIA com a Intel ausente, o painel está roteado para a dGPU (mux em modo
  discreto). Se vier da Intel, o painel passa pela iGPU e a dGPU é offload.

Nada disso é alterado pelo diagnóstico: o app só lê a enumeração e os caminhos
de dispositivo.

Se o BIOS estiver em **Dynamic Graphics** (híbrido), a iGPU aparece em
`PCI display[1]`, mas o firmware deixa a dGPU com o memory decode desligado
(`command=0`). Nesse estado o app registra identidade, link PCIe e o dump de
256 bytes, emite `GA107 hybrid note: ...` e para antes de BAR0, `full-capture`
e PROM por segurança — a captura fria completa precisa do modo **Discrete
Graphics**. As configuration tables (`ACPI.BIN`/`SMBIOS.BIN`) rodam antes do
`target` e são gravadas nos dois modos, porque são caminhadas em RAM do
firmware e não tocam a GPU.

### 6.2 Conferir `PROM.BIN` contra um dump do Windows

No Windows, com o driver NVIDIA carregado, salve a VBIOS pelo GPU-Z
(*Save VBIOS*) e compare com `RUNnn/PROM.BIN` do pendrive:

```bash
python - <<'PY'
import hashlib
prom = r'F:/GA107-PREFLIGHT/RUN03/PROM.BIN'   # ajuste para o RUNnn desejado
dump = r'F:/GA107-PREFLIGHT/VBIOS/stock.rom'
p = open(prom, 'rb').read()
s = open(dump, 'rb').read()
off = s.find(p[:64])          # deslocamento do mesmo cabeçalho dentro do dump
n = min(len(p), len(s) - off)
i = 0
while i < n and p[i] == s[off+i]: i += 1
print('offset', hex(off) if off >= 0 else off)
print('prefixo comum', i, 'de', n)
print('sha256 janela', hashlib.sha256(p).hexdigest())
print('sha256 dump  ', hashlib.sha256(s).hexdigest())
PY
```

Os dois arquivos **não** têm o mesmo layout e não devem ser comparados pelo
hash inteiro:

- `PROM.BIN` é a janela crua de 1 MiB a partir de `BAR0+0x300000` e começa no
  cabeçalho PCI `55 AA` (`VIDEO` em `0x0E`, `IBM VGA Compatible` em `0x1E`,
  `PCIR` em `0x170` com `10de:25ec`).
- O dump do GPU-Z começa com `NVGI`, tem 999.424 bytes nesta máquina e embute a
  mesma janela a partir de `+0x9400`.

Resultado verificado nesta máquina: prefixo comum de **752.128 bytes**, com
todo `PCIR`/`NPDS`/`NPDE`/`RPR`/`LU`/`UPR` no mesmo deslocamento relativo. As
únicas divergências (5.691 bytes em 24 faixas, entre `0xB7A00` e `0xEA55C`) são
metadados `NPDS`/`RPR`/`LIC`/`ULF` que a janela crua lê como flash apagada
(`0xFF`) e a imagem fornecida pelo driver traz preenchida — diferença de
caminho de leitura no rabo da ROM, não no código.

Isso mostra que as duas leituras são **consistentes**; não prova que a VBIOS é
autêntica, porque uma imagem modificada apareceria igual nos dois caminhos.

### 6.3 SS0/SS1: o que são e o que **não** dizem

`SS0` e `SS1` são lidos de `BAR0+0x82381c` e `BAR0+0x823820`, no bloco GC6
island *always-on* (offsets tirados dos headers 610.43.03 citados em
`unlock/vendor/gfw_eval.h`). São **estado escrito pelo firmware no POST** e
lidos pelo driver — os "selectors" que o caminho de escrita experimental
sobrescreve com `SS0=0x88888888` / `SS1=0x8`.

Não são bit de trava, ID de chip nem valor estável:

| Máquina | chip | SS0 | SS1 |
|---|---|---|---|
| este notebook, RUN00 | `0xb77000a1` | `0x74747025` | `6` |
| este notebook, RUN03 | `0xb77000a1` | `0x74747021` | `6` |
| este notebook, RUN04 | `0xb77000a1` | `0x74747021` | `7` |
| este notebook, RUN05 | `0xb77000a1` | `0x74747025` | `6` |
| este notebook, RUN06 | `0xb77000a1` | `0x74747021` | `6` |
| 3090 (perfis stock do repo) | `0xb72000a1` | `0x03100062` / `0x03000062` | — |
| 3090 (B550M) | `0xb72000a1` | `0x01320155` | `6` |
| 3090 Ti (B660M) | `0xb72000a1` | `0x02165162` | `7` |
| 3080 (candidato) | `0xb72000a1` | `0x74140020` | `7` |
| 3060 (H610M) | `0xb76000a1` | `0x06204001` / `0x06206001` | `6` / `4` |

O valor muda entre boots na mesma placa — inclusive nos 3090, que é por isso
que os perfis usam `entryLatched*` em vez de exigir um valor fixo. No GA107,
`0x74747025` (RUN00) e `0x74747021` (RUN03) diferem só no byte baixo.

Portanto a classificação correta do GA107 é: **token opaco de entrada**, não um
indicador de "travado/destravado". O que dá para afirmar:

- a leitura é real, não falha: `GuRead32` retorna `0xffffffff` em erro e
  `0xffffffff` é rejeitado explicitamente pelo latch;
- não é sentinela de escrita (`0x88888888`), nem de falha (`0xbadf0000`), nem
  alias do PROM (o valor não existe em `PROM.BIN`);
- `SS1=6` está dentro da faixa aceita pelo código (`SS1<=0xf`).

Comparar esse valor com o "stock GA102" não classifica nada: são placas e
firmwares diferentes, e o próprio GA102 aparece com dois valores no repo.
Qualquer perfil baseado em valor fixo de SS0 seria rejeitado nesta máquina.

### 6.4 Por que o artefato padrão não tem caminho de escrita

Não é só uma escolha conservadora — o build padrão do GA107 não tem caminho de
escrita:

- `build.ps1` recusa `-ExperimentalUnlock`/`-StockProfile` com
  `Gpu=GA107-25EC`; o caminho de escrita só existe com `-ExperimentalGA107`
  explícito (seção 6.7).
- `port.h:71-89` força `GU_PREFLIGHT_ONLY=1` no build padrão e gera `#error` se
  GA107 aparecer com `GU_EXPERIMENTAL_3090` ou `GU_HOST_WRITE_TEST`;
  `GuWrite32` retorna antes de qualquer `Mem.Write`.
- `ColdCheck` retorna `EFI_NOT_READY` para GA107 antes de verificar perfil, e
  `Gu.profile_verified` permanece falso; todo guard de escrita exige esse bit.
- No build read-only o PROM do GA107 tem `pinned=0` (apenas captura, sem hash
  revisado fixado no artefato), então `Gu.prom_verified` nunca fica verdadeiro.

O perfil opt-in da seção 6.7 afrouxa esses guardas **somente** com o switch
explícito, mas continua faltando a evidência que o caminho desktop usa:

1. layout de firmware da GA107 — a ponta já foi medida na RUN06
   (`wpr_end=0x17ff00000`, `frts=0x17fe00000`, seção 6.5); faltam confirmar em
   hardware as faixas seguintes (`boot`/`gsp`/`heap`/`nonwpr`), que dependem do
   tamanho do booter lido do ROM, e o patch de FRTS no silício;
2. endereço de patch de FRTS e tamanho de WPR2 — o parser do ROM já acha o
   descritor FWSEC v3 e a assinatura da versão de fuse; falta confirmar em
   hardware que o FWSEC grava `wpr_lo=0x17fe000`/`hi=0x17ff000` e sai com
   scratch sem erro;
3. comportamento de FLR validado neste notebook híbrido (painel pela dGPU/mux);
4. procedimento de recuperação caso o GFW não volte — no desktop um power cycle
   resolve; num notebook a bateria é interna.

Nada disso se obtém sem mais leituras e sem risco. Por isso o alvo padrão segue
read-only; o perfil experimental é opt-in, não foi executado em hardware e está
documentado em [GUIA-EXPERIMENTAL-GA107.md](GUIA-EXPERIMENTAL-GA107.md).

### 6.5 Layout de firmware medido no hardware (RUN06)

A RUN06 incluiu os insumos de `unlock_transaction_layout` e a linha
`GA107 layout estimate` reproduziu no próprio firmware o cálculo do kernel:

| Insumo | Offset | Valor cru | Interpretação |
|---|---|---|---|
| `fb_mb` | `0x1183a4` | `0x1800` | 6 GiB de FB utilizável |
| `vga` | `0x625f04` | `0x1` | bit 3 limpo → base padrão `FB − 1 MiB` |
| `mmu_plm` | `0x1fa7c8` | `0x45cb8f` | bit 0 ligado, trava de MMU ativa |
| `mmu_lo` | `0x1fa82c` | `0x100000` | `VAL<<12` = `0x10000000` (256 MiB) |
| `mmu_hi` | `0x1fa830` | `0x16ffff0` | `VAL<<12` = `0x16ffff000`, **não** é o topo do FB |
| `wpr2_lo` | `0x1fa824` | `0x1ffffe00` | `wpr2_hi=0` → WPR2 desligado no boot frio |

Com isso o cálculo do kernel dá `vga_base=wpr_end=0x17ff00000` e
`frts=0x17fe00000`, exatamente o valor previsto e igual ao log de uma
`10de:25ec` Dell com o mesmo caminho. A trava de MMU cai em `0x16ffff000`
(≈256 MiB abaixo do topo), então o kernel imprime `mmu lock ignored: high
address is not the FB top` e usa a reserva padrão — o `frts` **não** é
deslocado por ela. O `wpr2_lo` de boot (`0x1ffffe00`, com `hi=0`) é o estado
desligado: depois do FWSEC ele deve virar `lo=0x17fe000`/`hi=0x17ff000`, que é
justamente o par que o caminho de escrita valida (`wpr_lo>>4 == frts>>12`).

A RUN06 é a primeira em que os 19 offsets foram lidos sem falha
(`entries=19 failed=0`), então o layout deixou de ser estimativa de documento e
passou a ter medição da placa.

### 6.6 Formato dos binários e limites da captura

Todos os arquivos são little-endian e começam por um magic ASCII, então uma
captura vazia ainda é um arquivo válido e identificável.

| Arquivo | Layout |
|---|---|
| `ACPI.BIN` | `GUACPI01`, u32 nº de registros, u32 tamanho total, depois N × {char[4] assinatura, u32 tamanho, u32 offset, u32 reservado} e os payloads alinhados em 4 bytes. Inclui o RSDP, o próprio XSDT/RSDT, as tabelas que ele aponta, e o DSDT/FACS referenciados pelo FACP (campos estendidos de 64 bits, com fallback para os de 32 bits). Até 64 registros e 2 MiB. |
| `SMBIOS.BIN` | `GUSMBIOS`, u8 fonte (0 nenhuma, 2 SMBIOS 2.x, 3 SMBIOS3), u8 major, u8 minor, u8 reservado, u32 tamanho da tabela, u32 nº de estruturas, tabela crua. O fim é achado caminhando as estruturas até a type 127, não o tamanho máximo do entry point. |
| `EDID.BIN` | `GUEDID01`, u32 nº de registros, u32 reservado, N × {u32 fonte (1 ativo, 0 descoberto), u32 tamanho, u32 offset}, payloads seguidos. Até 4 EDIDs de 128–4096 bytes, cada um começando em `00 FF FF FF FF FF FF 00`. |
| `CONFIG.BIN` | Exatamente 4096 bytes crus de config space. `valid=` no relatório diz quantos bytes foram lidos antes do primeiro erro (a leitura para ali, o resto fica zero). |
| `PCI.BIN` | `GUPCI001`, u32 registros gravados, u32 tamanho do registro (272), depois por função: u32 segmento, u32 BDF, u32 vendor/device, u32 class/revision, 256 bytes de config. Ordem = enumeração do firmware. |
| `MMIO.BIN` | `GUMMIO01`, u32 nº de entradas (19), u32 tamanho (320), depois por offset: u32 offset, u32 valor (0 em erro), u32 `EFI_STATUS`, u32 reservado. |

Allowlist de MMIO (19 offsets de 32 bits, somente leitura): `0x0`, `0x4`
(PROM/PMC boot straps), `0x110100` (Falcon CPUCTL), `0x110118` (GSP config),
`0x118128`/`0x118234` (GFW PLM/boot), `0x1183a4` (tamanho de memória),
`0x1fa828` (WPR2_HI), `0x823804`/`0x82381c`/`0x823820` (PLM/SS0/SS1) — os
mesmos onze de antes — mais os insumos de layout que o kernel lê antes de
qualquer firmware: `0x625f04` (base do workspace VGA), `0x1fa7c4`/`0x1fa7cc`
(PLM de WPR/config), `0x1fa7c8`/`0x1fa82c`/`0x1fa830` (trava de MMU: PLM,
endereço baixo e alto), `0x1fa824` (WPR2_LO) e `0x823818` (FEAT readout 1,
máscara de velocidade). Nada fora dessa lista é lido.

Exclusões explícitas: bloco de fuses, PMU/clock/thermal, BAR1/BAR3, PROM além
da janela de 1 MiB e qualquer escrita, reset, FLR, DMA ou release de driver.
As capturas usam leitores que **não** marcam falha global
(`GuRead32Optional`/`GuConfigReadOptional`); por isso um EDID ausente, uma
configuration table faltando ou um registrador ilegível não derrubam a run —
eles aparecem como `failed=`/`source=none` no relatório e o arquivo é gravado
mesmo assim. Só uma falha de I/O do log/arquivo aborta.

Ordem dos estágios: `firmware-tables` roda logo após `secure-boot`, antes do
`target` (são caminhadas em RAM do firmware); `full-capture` roda depois de
`bar0`, porque a allowlist de MMIO exige o tamanho descoberto do BAR, e antes
de `prom`, que continua sendo a última leitura da GPU.

### 6.7 Perfil experimental de escrita (opt-in)

Além do diagnóstico read-only, existe um alvo experimental que compila o
caminho de escrita para esta placa. Ele **não** é produzido pelo build padrão e
exige o switch explícito:

```powershell
.\build.ps1 -Gpu GA107-25EC -ExperimentalGA107 -StockProfile entryLatchedSs1Full
```

Saída em `build/ga107-experimental/<perfil>/RTX3050-EXPERIMENTAL-<perfil>.EFI`.
As políticas são `entryLatchedSs1Preserve` e `entryLatchedSs1Full`; ambas
travam o par `SS0`/`SS1` da entrada, usam `SS0=0x88888888` e só armam depois de
PROM pinada, assets verificados e confirmação manual `U`. O procedimento, os
assets, os riscos e a recuperação estão em
[GUIA-EXPERIMENTAL-GA107.md](GUIA-EXPERIMENTAL-GA107.md).

Nenhum build experimental foi executado em hardware; os testes host usam o
PROM real da RUN06 com a E/S de firmware simulada. O artefato padrão deste guia
continua read-only.

## 7. O que enviar de volta

Envie, nesta ordem de importância:

1. `REPORT.TXT` completo (mesmo truncado, se travou).
2. `build-manifest.json` + `pe-verification.json` do build usado.
3. `sha256` do `.EFI` efetivamente copiado para o pendrive.
4. Contexto: BIOS (`NECN53WW`?), versão do driver NVIDIA, se o Secure Boot
   estava ligado ou desligado na coleta, e se o boot foi por F12 ou entrada
   fixa.

Com esses dados é possível montar um perfil de família GA107 (chip, memória,
selectors, hash de PROM, BAR) sem reutilizar nenhum pin de GA102 — e só então
avaliar se um caminho de escrita faz sentido.

## 8. Problemas comuns

| Sintoma | Causa provável | Ação |
|---|---|---|
| O pendrive não aparece no F12 | USB Boot desligado, Fast Boot ligado ou stick Legacy | reativar USB Boot, desativar Fast Boot, refazer o pendrive em UEFI/FAT32 |
| Volta ao menu sem gravar nada | Secure Boot ligado bloqueou o binário | desligar Secure Boot (seção 3) |
| `Preflight or logging failed; no new attempt will start.` | falta `\GA107-PREFLIGHT`, volume não é FAT32 ou o loader não está em USB | conferir o layout da seção 2 |
| Pasta `RUNnn` criada, mas sem `REPORT.TXT` | volume cheio ou somente leitura | trocar o pendrive / liberar espaço |
| `REPORT.TXT` cortado no meio | travamento durante a coleta | enviar assim mesmo; a última linha indica a etapa |
| `ACPI.BIN` com 16 bytes / `SMBIOS.BIN` com 20 bytes | o firmware não expôs essas configuration tables | não é falha; a captura é opcional e o motivo está no relatório |
| `MMIO.BIN` com `failed=1` ou mais | um offset da allowlist não respondeu (ex.: bloco sem clock) | a captura continua; o valor fica 0 e o status é registrado |
| Reinício em loop | firmware reexecutando o pendrive | remover o pendrive, religar e reativar o Secure Boot |
| Hash do `.EFI` diferente | build alterado ou cópia corrompida | recompilar e recopiar |

Depois da coleta, sempre: reativar Secure Boot e reativar o BitLocker.
