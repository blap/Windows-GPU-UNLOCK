# GA107 — perfil experimental de escrita (opt-in)

Guia do perfil **experimental, opt-in e não executado em hardware** para a
RTX 3050 6GB Laptop (GA107, `10de:25ec`, subsistema `17aa:3d06`). O artefato
padrão do projeto continua **somente leitura**; nada neste guia acontece sem
compilar com uma opção explícita e confirmar `U` no boot.

> **Leia antes de tudo.** Não há evidência de hardware para este perfil. Os
> testes host usam o PROM real da RUN06 e o código de produção com toda a E/S
> de firmware simulada; eles provam as travas e a sequência, não que a GPU
> aceita a transação. Nenhum build experimental foi rodado nesta máquina. Se
> você não aceita o risco de tela preta, travamento ou recovery do BitLocker,
> use o diagnóstico read-only ([GUIA-PREFLIGHT-GA107.md](GUIA-PREFLIGHT-GA107.md))
> ou a rota Linux já documentada em [GUIA-DUALBOOT-GA107.md](GUIA-DUALBOOT-GA107.md).

## 1. O que o perfil faz

O build experimental reaproveita o caminho de unlock do RTX 3090
(assets 610.43.03, FWSEC, FLR, bootstrap) e adiciona duas políticas
*entry-latched* para o GA107. Elas existem porque o valor de `SS0`/`SS1` muda
entre boots nesta placa (RUN00 `0x74747025`, RUN03/04/06 `0x74747021`, `SS1` 6
ou 7); um perfil de valor fixo seria rejeitado.

| Política | `SS0` | `SS1` | Uso |
|---|---|---|---|
| `entryLatchedSs1Preserve` | `0x88888888` | **não escreve**; preserva o valor de entrada | experimento mais conservador |
| `entryLatchedSs1Full` | `0x88888888` | uma escrita guardada para `0x8` | repete o alvo do caminho desktop |

Ambas as políticas travam (`latch`) o primeiro par `SS0`/`SS1` lido com todas
as checagens exatas válidas. Toda rechecagem posterior precisa devolver
exatamente o mesmo par; qualquer mudança entre o início, o `U` e o release do
driver aborta sem escrever. O latch recusa `SS0=0`, `0xffffffff`, prefixo
`0xbadf…`, `0x88888888` e `SS1>0xf`.

O perfil **não** grava na VBIOS. A alteração é volátil: um power cycle volta ao
stock. Se o efeito sobrevive ao carregamento do driver Windows, ao D3 ou a um
reboot **não foi medido** — trate como desconhecido até validar.

## 2. Compilar

```powershell
cd C:\Users\bruno\Desktop\unlockGPU\unlock
.\build.ps1 -Gpu GA107-25EC -ExperimentalGA107 `
  -StockProfile entryLatchedSs1Full `
  -Clang '.\tools\clang-gcc.cmd' `
  -LldLink 'C:/Program Files/Microsoft Visual Studio/18/Community/VC/Tools/Llvm/x64/bin/lld-link.exe'
```

Troque `entryLatchedSs1Full` por `entryLatchedSs1Preserve` para a política sem
escrita de `SS1`. Saídas:

- `build/ga107-experimental/<perfil>/RTX3050-EXPERIMENTAL-<perfil>.EFI`
- `.map`, `pe-verification.json`, `build-manifest.json`

O manifesto registra `CanArm=true`, `ManualConfirmation` com `U`/Esc/30 s,
`PromSha256=875f0608…59cce`, chip esperado `0xb77000a1`, memória `0x1800` e a
política escolhida. `build.ps1` recusa:
`-ExperimentalGA107` sem `-Gpu GA107-25EC`, perfil fixo (`original…`,
`observed…`), `-ExperimentalUnlock` junto, ou `-StockProfile` sem perfil
experimental. O build padrão (`-Gpu GA107-25EC`) continua read-only.

Hashes de referência do build local desta árvore (mudam com qualquer alteração
de fonte; confie no `build-manifest.json` do seu build):

| Artefato | Bytes | SHA-256 |
|---|---:|---|
| `RTX3050-EXPERIMENTAL-entryLatchedSs1Full.EFI` | 69.120 | `845a4ea90d6b49562caaddaf85d19fc3c30441c8c97f2fb6dbd5c0b689a853f5` |
| `RTX3050-EXPERIMENTAL-entryLatchedSs1Preserve.EFI` | 69.120 | `ce9b6aac68da05a2c00fc8745f1d781146d9cdf467117b9891bcd5a87ce1a24c` |

## 3. Rodar os testes host

```powershell
.\test-all.ps1 -Gpu GA107-25EC -ExperimentalGA107 -WithLocalFixtures `
  -StockProfile entryLatchedSs1Full `
  -Clang '.\tools\clang-gcc.cmd' `
  -VcVars 'C:/Program Files/Microsoft Visual Studio/18/Community/VC/Auxiliary/Build/vcvars64.bat'
```

O teste carrega por padrão `F:/GA107-PREFLIGHT/RUN06/PROM.BIN`; use `-Prom`
para apontar outro dump. O PROM precisa ter exatamente o hash pinado, senão o
teste falha. `-WithLocalFixtures` habilita quatro jobs: `profile-lock`,
`ga107-experimental-<perfil>`, `sha` e `core6GB-<perfil>`; este último reproduz
a transação com o núcleo real e E/S simulada. Os cinco assets são lidos de
`analysis/pinned-assets` por padrão (`-Assets` para outro diretório) e
revalidados por tamanho e SHA-256 antes do replay. Como gerá-los
nativamente no Windows está em `docs/ASSETS.en.md`.

Sem `-WithLocalFixtures` a suíte termina em **PARTIAL** e o JSON registra
`StockTransactions="BLOCKED: missing stock asset fixtures"` e
`ExperimentalComplete=false`.

Resultado esperado do replay completo (verificado em 2026-11-06 com o PROM real
e os cinco assets): `AllPassed=true`, `ExecutedTestsPassed=true`,
`ExperimentalComplete=true`, `HardwareAccess=false`, modo
`ga107-experimental-host-mocks`, arquivo
`build/tests/ga107-experimental-<perfil>/test-results-ga107-experimental.json`.
Isso **não** é qualificação de hardware nem autoriza afirmar sucesso do unlock.

## 4. Pendrive experimental

O layout é diferente do diagnóstico: a pasta é `\GA107-EXPERIMENTAL\` e os
assets ficam dentro dela. O app **não cria** nenhuma das duas.

```
X:\
├─ EFI\
│  └─ BOOT\
│     └─ BOOTX64.EFI          <- copie o RTX3050-EXPERIMENTAL-<perfil>.EFI
└─ GA107-EXPERIMENTAL\
   ├─ ASSETS\
   │  ├─ booter_load_ga102.bin        61.256 bytes
   │  ├─ v67-ga102-610.43.03.bin      64.000 bytes
   │  ├─ gsp_ga10x.bin                84.277.400 bytes
   │  ├─ gsp_boot_ga102.bin           24.576 bytes
   │  └─ gsp_boot_desc_ga102.bin       84 bytes
   └─ RUNnn\                   <- criada pelo app, com REPORT.TXT
```

Os assets são os mesmos `610.43.03` do caminho GA102/GA10x e são verificados
por tamanho e SHA-256 antes de qualquer escrita. Um arquivo ausente, truncado
ou trocado para a execução em `stage=assets`, antes de armar.

| Asset | SHA-256 |
|---|---|
| `booter_load_ga102.bin` | `056cbc064a888f80717726c54d7f64fcd68044d123870c95a74f37f4975dcaa4` |
| `v67-ga102-610.43.03.bin` | `2a0aa1f86d0b6afff5214d641d87d46dc98ef06ed908ff05d0ddbad5ffb7e197` |
| `gsp_ga10x.bin` | `572373620a37418f24dc16b5031c39338778c3257e48e8408de9a57291b24f3a` |
| `gsp_boot_ga102.bin` | `3df651acb174fd5f5561a1996965b192f50c5d763168446ed0d4ead19d895768` |
| `gsp_boot_desc_ga102.bin` | `cc5a3fc1f4c47f2fe107b1b68f0176d8a448e6dec84b575e5560ccef5262bf15` |

> **Compatibilidade não verificada.** Esses assets são do GA102/GA10x. O parser
> do ROM confirma a geometria FWSEC do GA107 (imagem em `0x41af4`, `0xed00`
> bytes, `engine_mask=0x400`, `ucode_id=9`, quatro assinaturas em `0x300`), e o
> patch de FRTS em `0x17fe00000` passa no teste host. Nada prova que o firmware
> aceita esses blobs no silício do GA107.

## 5. Pré-requisitos e o que é validado antes de escrever

1. **Secure Boot desligado.** Diferente do read-only, o experimental exige
   `SecureBoot=0`; com Secure Boot ligado ele retorna `EFI_SECURITY_VIOLATION`
   sem tocar a GPU. Suspenda o BitLocker antes (seção 9).
2. **PROM pinada.** A janela de 1 MiB em `BAR0+0x300000` precisa ter SHA-256
   `875f06080b2f44e2aa1a594c443be7f268ec4ba2021d2f03f0336dfe2bb59cce`.
   Se uma atualização de BIOS mudar a VBIOS, o build **recusa**; não contorne o
   hash sem revisar o dump e recompilar.
3. **Identidade e estado frio.** Alvo em `0:1:0.0`, `10de:25ec`, subsistema
   `17aa:3d06`, classe de display, decode de memória; chip `0xb77000a1`,
   memória `0x1800`, GFW `0x8b8f/0x3ff/0x10`, `WPR2_HI=0`, PLM `0xffffff8f`.
   A RUN06 desta máquina devolveu exatamente esses valores.
4. **Topologia de vídeo.** Exatamente um GOP cujo pai PCI resolve para o alvo
   (`10de:25ec`/`17aa:3d06`), mais no máximo um *shadow* de console sem caminho,
   com modo idêntico ou stub `BltOnly`. A RUN06 mostra dois GOPs: o físico no
   alvo e o console sem caminho, o que o gate aceita.
5. **Seletores.** O latch descrito na seção 1; qualquer mutação depois do latch
   (inclusive entre o `U` e o release) aborta.
6. **Assets.** Os cinco arquivos da seção 4, com tamanho e hash exatos.

As checagens são repetidas depois da tomada de ownership, depois do `U` e
depois do release do driver. O código também revalida config, BAR0, PROM e
estado frio. Se qualquer uma falhar, nenhuma escrita, DMA, FLR ou release
adicional ocorre.

## 6. Executar no notebook

1. Prepare o pendrive da seção 4, em FAT32. Confira o hash do `.EFI` copiado.
2. Desligue de verdade: `shutdown /s /f /t 0`, desconecte o carregador, segure
   o power por ~30 s, conecte o pendrive e ligue. Não use "Reiniciar".
3. Entre na BIOS (`F2`), desligue o Secure Boot e o Fast Boot, salve e saia.
4. Abra o menu de boot (`F12`) e escolha a entrada UEFI do pendrive.
5. O app abre o console, cria `\GA107-EXPERIMENTAL\RUNnn\REPORT.TXT` e mostra:
   `EXPERIMENTAL MANUAL UNLOCK: profile=… exact RTX3050 6GB Laptop (10de:25ec) /
   target display / verified PROM and assets.` e, na linha seguinte,
   `Press U to attempt once; Esc or 30-second timeout cancels.`
6. **Só pressione `U` se você aceitou os riscos.** `Esc` ou 30 s cancelam sem
   escrever. O timeout é `EFI_TIMEOUT`; o cancelamento é `EFI_ABORTED`.
7. Com `U`, o app revalida tudo; se houver um driver de firmware dono do
   controlador, ele libera esse driver uma vez (`DisconnectController`),
   re-resolve o `PciIo` e revalida config, BAR0, PROM, estado frio e display
   antes da transação.
8. **A tela pode apagar ou congelar** quando o driver GOP da dGPU é liberado,
   porque o painel desta máquina está na própria dGPU e não há iGPU ativa no
   firmware. Enquanto o console responde, o app grava e dá flush linha a
   linha; se a saída de console falhar, ele trata como falha de log e **aborta
   antes da transação**, deixando o relatório no ponto alcançado. **Não
   desligue, não remova o pendrive e não reinicie durante a transação.**
   Aguarde e depois leia o `REPORT.TXT` no pendrive.
9. Se a limpeza não puder ser provada, o app imprime
   `STOP: cleanup cannot be proven.…` e trava de propósito. Aí só resta
   desligar fisicamente pelo botão (seção 9).

Linhas importantes do relatório:

| Linha | Significado |
|---|---|
| `BUILD MODE: EXPERIMENTAL MANUAL UNLOCK …` | binário certo, perfil escolhido |
| `live PROM hash matched=1` | VBIOS confere com o pin |
| `GOP result: valid=1 target_physical=1` | painel no alvo, sem GOP concorrente |
| `entry selectors: latched_once=1 …` | par `SS0`/`SS1` travado |
| `ownership: …` | controlador reservado ou release adiado |
| `driver release: status=… refresh=… same_pci=1` | release único e re-resolução |
| `transaction result=0 …` | transação retornou sucesso no núcleo |
| `FINAL status=0x0 … attempted=1 … clean=1` | tentativa única e limpeza provada |

`FINAL status=0x8000000000000006` e `attempted=0` significam recusa/timeout
antes de qualquer escrita — não é sucesso, mas é o desfecho seguro.

## 7. Depois do boot

1. Desligue pelo botão, remova o pendrive, religue.
2. Reative o Secure Boot (`F2`) e o BitLocker
   (`manage-bde -protectors -enable C:`).
3. No Windows, valide **imediatamente** (GPU-Z, `nvidia-smi`, um GEMM). O
   efeito é volátil e pode não sobreviver ao carregamento do driver ou ao D3;
   um power cycle sempre volta ao stock.
4. Se o Windows não inicializar a GPU, faça um cold boot e repita o
   diagnóstico read-only; não repita a transação às cegas.

## 8. Riscos conhecidos

- **Hardware não testado.** Não há execução real deste build. O caminho pode
  falhar de formas não observadas; o teste host não cobre o silício.
- **Assets compartilhados com GA102.** A geometria FWSEC e a assinatura do
  GA107 foram conferidas, mas a compatibilidade dos blobs `610.43.03` com o
  GA107 não foi provada. Um asset incompatível pode derrubar o engine ou
  travar o boot.
- **Tela preta sem fallback.** A iGPU está ausente no firmware (RUN06) e o
  painel é da dGPU. O release do driver pode apagar a tela. O app tenta
  reconectar o driver de firmware quando a rota se perde antes da transação,
  mas isso não cobre uma tela perdida durante ou depois da escrita; nesse caso
  a recuperação é desligar fisicamente (bateria interna, sem remoção).
- **FLR em notebook híbrido.** O FLR é suportado no config, mas o
  comportamento neste notebook não foi validado. Se a limpeza falhar, o app
  tenta conter o BME e trava para não devolver o controle sujo ao firmware.
- **Persistência desconhecida.** O unlock é volátil por construção; se o
  driver Windows re-trava os seletores no load/D3 é justamente o que falta
  medir. Não conte com o efeito depois de um reboot.
- **BitLocker/Secure Boot.** Desligar o Secure Boot muda PCRs; sem a recovery
  key o Windows pode pedir recuperação. Suspenda o BitLocker com
  `-rebootcount 2` e reative depois.
- **Atualização de BIOS/EC.** Pode mudar PROM, GFW, seletores ou descritores
  FWSEC. Refaça o diagnóstico read-only e recompile/re-pine antes de qualquer
  nova tentativa.
- **Garantia/termos.** É um caminho não oficial; pode afetar garantia,
  anti-cheat, estabilidade e consumo. O risco é seu.

## 9. Recuperação

- **Cancelou, timeout ou recusa:** nada foi escrito. Desligue, remova o
  pendrive, reative Secure Boot e BitLocker.
- **Tela apagou após o `U`:** o app tenta se recuperar sozinho apenas se a
  rota do painel desaparecer **antes** de qualquer escrita na GPU (janela entre
  o release do driver de firmware e o início da transação): ele fecha a posse
  exclusiva, reconecta os drivers de firmware, refaz a checagem de display e
  grava `console restore: status=… display=…` no `REPORT.TXT`. A tentativa é
  abortada e o app trava do mesmo jeito; a recuperação serve para você ler a
  mensagem `STOP`. Se a tela continuar apagada, aguarde alguns minutos (o
  relatório é gravado e sincronizado a cada linha). Se não houver sinal de
  vida, segure o power por ~10–30 s. Remova o pendrive e ligue. A bateria é
  interna; não tente abrir o notebook.
- **Mensagem `STOP: cleanup cannot be proven`:** desligue fisicamente; não
  continue para o Windows. No próximo boot, rode o diagnóstico read-only e
  guarde o `REPORT.TXT` da run que travou.
- **Windows com código 43, tela preta ou sem GPU:** cold boot (desligar,
  carregador fora, power 30 s). Se persistir, inicialize um live USB/Linux e
  colete o estado; a VBIOS não foi gravada, então o stock deve voltar.
- **BitLocker pedindo recovery:** use a chave guardada antes do procedimento.
  Se você não a tem, não desligue o Secure Boot.

## 10. O que enviar de volta

1. `REPORT.TXT` completo da run (mesmo truncado).
2. SHA-256 do `.EFI` usado e `build-manifest.json` + `pe-verification.json`.
3. Perfil (`entryLatchedSs1Preserve` ou `entryLatchedSs1Full`).
4. Estado do Secure Boot no boot, presença/ausência dos assets e se houve
   release de driver.
5. O que o Windows mostrou depois (GPU-Z/`nvidia-smi`, GEMM antes/depois) e se
   o efeito sumiu após reboot/power cycle.

Sem esses dados não há como distinguir “a transação rodou e o Windows
re-travou” de “a transação nunca escreveu”. O perfil continua experimental
até que exista uma execução real documentada.
