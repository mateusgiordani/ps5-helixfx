# Uma árvore de desenvolvimento

Desde 21/12/2026, trabalhe na raiz do repositório (`ps5-helixsr` / `ps5-helixfx`), branch `main`. Abra o terminal nessa raiz. A consolidação está na cópia local, inclusive fontes novas ainda fora do índice. Um clone de origin/main ou um arquivo de HEAD não reproduz este estado.

| Área | Local |
|---|---|
| Runtime F8, streaming, cache, memória | `native/m3b3/` e `native/m3b3/fsr4/` |
| Loader, preferências, stage | `native/one/` e `native/m2r/` |
| Driver e receitas de build | `driver/`, `toolchain/` e `patches/` |
| Empacotador BYOF | [tools/helixsr-byof](../../tools/helixsr-byof/README.md) |
| Perfis, diagnóstico e testes | `tools/helixsr/`, [Wave E](wave-e.md), [qualidade](night-quality.md), [Preset K](model-k-vulkan.md) |
| Dados privados | `artifacts/` para toolchain local, modelos, ELF, capturas e relatórios de execução |

O runtime veio da cópia de trabalho de ps5-vicefx em 3acf1d0, incluindo alterações locais. A base privada e715eb1 manteve os experimentos HelixSR. Os dois repositórios têm históricos independentes. O remoto, o catálogo público e a automação de publicação não foram trocados.

## Build no WSL

Use a toolchain já preparada em `artifacts/ps5-build/toolchain`, PS5SX2 em `artifacts/PS5SX2`, PSBC em `~/psbc` ou `HX_PSBC` e os seis modelos BYOF de teste em `artifacts/byof-six`. Os scripts copiam fontes do checkout para um diretório temporário. Nunca execute scripts de patch de staging na raiz.

```bash
bash tools/helixsr/build_canonical.sh
HX_DEFAULT=1 HX_WAVE_COST=1 HX_OUTPUT_MIX=lds bash tools/helixsr/build_wave32.sh
HX_DEFAULT=1 HX_WAVE_COST=1 HX_OUTPUT_MIX=fp16 bash tools/helixsr/build_wave32.sh
```

O primeiro comando fixa BYOF, Wave32, `fast_fma32` e self-mount no sandbox (sem dependência do ShadowMount+, sem instrumentação), mesmo com variáveis de diagnóstico herdadas. As referências geradas são `artifacts/external-f8-heap/vicefx-external.elf` (payload standalone) e `artifacts/external-f8-heap/vicefx-external-auto.elf` (auto-launcher residente). Os demais comandos geram diagnósticos separados. Nenhum desses comandos envia arquivos ao console. Não versionar pesos, shaders derivados, DLLs, pacotes de modelo ou capturas.

## Model K

O build canônico também salva `mod-native.elf` em `artifacts/external-f8-heap/`. É o módulo gráfico interno. Use o standalone ou o auto-launcher para iniciar. O mesmo módulo oferece E e K Wave32 com Fast FMA32, FSR4 Lite/Full externos e LSFG habilitado com `G6_FSR4_LSFG=1`. O empacotamento usa `NODLL=1`. O self-mount dispensa ShadowMount+.

Coloque em `/data/helixsr/` apenas os modelos próprios desejados. E usa os seis `model-e-w32-*.hxbin` NT16 e FSR4 usa `fsr4-f8-lite.f4bin` e `fsr4-f8-full.f4bin`. K procura `model-k-w32-<entrada>-<saída>.hxbin` e tenta o nome sem `w32-` se não abrir o primeiro. Exemplo de nome válido para o pacote Wave32 de 720p para 1440p, `model-k-w32-1280x720-2560x1440.hxbin`. Só o LSFG requer `/data/ps5-lsfg/Lossless.dll`.

Para empacotar as gravações locais disponíveis no WSL, use uma pasta de saída privada. A opção `--all` procura os seis diretórios `frame-<altura de entrada>-<altura de saída>`. Arquivos diferentes existentes são preservados. O empacotador e o leitor exigem assinaturas conhecidas por par. Para incluir um novo par, capture e valide o trace, o layout, o template e as tabelas antes de registrar as assinaturas em `pack_hxkbin.py` e `hxk_bundle.h`. Renomear outro perfil não funciona.

```bash
export LD_LIBRARY_PATH="$PWD/artifacts/ps5-build/toolchain/local/usr/lib/x86_64-linux-gnu"
python3 -B tools/helixsr-byof/pack_hxkbin.py artifacts/model-k artifacts/model-k/kernels artifacts/model-k-ps5 --all --wave32 --validator artifacts/ps5-build/toolchain/local/usr/bin/spirv-val
```

| Entrada → saída | HXPS5K01 | Mínimo F4 em bytes | Reserva isolada |
|---|---|---:|---:|
| 720p → 1440p | Validado no host | 276.450.568 | 280 MiB |
| 1080p → 1440p | Falta trace | Indeterminado | Indeterminada |
| 1440p → 1440p (DLAA) | Falta trace | Indeterminado | Indeterminada |
| 720p → 2160p | Validado no host | 562.196.232 | 554 MiB |
| 1080p → 2160p | Falta trace | Indeterminado | Indeterminada |
| 1440p → 2160p | Falta trace | Indeterminado | Indeterminada |

Os números desta tabela são da v1.3.1 (RG16F e buffers de exposição da captura). Veja os da v1.4.1 em `README.md`.

O mínimo de `hxk::minimum` somava a arena, dois buffers de 8.294.400 bytes, 8 bytes de exposição, 16 bytes por pixel de saída para os históricos, 8 por pixel das duas imagens de dimensão dupla e 8 por pixel do temporário. O F4 soma 2.048 bytes de UBO. A reserva normal usa o maior perfil elegível, adiciona 16 MiB e arredonda para cima em múltiplos de 2 MiB. O consumo físico ainda depende do alinhamento do driver. Sem arena e temporário, os componentes fixos por saída já somam 193.538.056 bytes em 1440p ou 414.722.056 em 4K. Não extrapole a arena dos traces de 720p.

**Memória e FG.** Os 320 MiB são uma referência de teste. O teto normal em `f4_defer` é 400 MiB. Em 1440p, K cabe nominalmente em 320 MiB com cerca de 56,36 MiB livres antes do alinhamento. O armazenamento de FG tem pool próprio (`g_f4fg_pool`). O LSFG usa ainda blocos do alocador padrão, verificados por `f4t_place_after`. Os dois caminhos competem pela memória total. A alocação de FG exige bloco contíguo e preserva 80 MiB para o jogo. A execução conjunta precisa de validação no console.

**4K experimental.** Selecione K, render 720p, saída 4K, FG desligado e Keep after restart ligado. Reinicie o jogo. A exceção ao teto só vale nesse lançamento salvo, com GAME TAA ativo como base, um bloco de pelo menos 554 MiB e pelo menos 634 MiB livres no total. O runtime recusa K 4K com FG reservado. Se faltar memória, K não aloca seus recursos fora do pool e o jogo continua com GAME TAA. O driver usa extensão máxima 8192 para as imagens de 7680 × 4320. O teste de host não mede VRAM física nem comprova imagem no PS5.

## Pacotes BYOF Nontemporal (NT16)

A otimização Nontemporal (`OpImageWrite` com bit `0x4000`, SPIR-V 1.6) nos shaders de saída do Model E Wave32 não exige alteração de driver ou ELF: o mesmo módulo gráfico canônico executa tanto o pacote original (`artifacts/model-e-default/`) quanto o derivado NT16 (`artifacts/model-e-nt16/`). Para gerar e validar os seis perfis NT16 preservando os originais para controle A/B/A:

```powershell
python -B tools/helixsr/pack_wave32.py --profile all --nt16
python -B tools/helixsr/test_nt16.py
python -B tools/helixsr/test_nt16_all.py
```

```bash
export LD_LIBRARY_PATH=artifacts/ps5-build/toolchain/local/usr/lib/x86_64-linux-gnu
python3 -B tools/helixsr/verify_wave_default.py --nt16 artifacts/ps5-build/toolchain/local/usr/bin/spirv-val
```

**Validação remota no PS5 (21/12/2026, `artifacts/ps5ctl/selfmount-nt16-night01/`):** o ELF canônico integrado `vicefx-external.elf` (`9b390a51`, módulo `c960dfa2`, 288 KiB livres) completou 3 ciclos B→A→B (PIDs 256, 278, 301) com todos os 6 pacotes Wave32 NT16 detectados em `/data/helixsr/` (incluindo carga LIVE do split-K de 20 pipelines `2560x1440 -> 2560x1440` com 177,5 MiB VRAM), 16/16 kernels do cache em 8–11 ms e `HX_1440p` em **2,05 / 2,09 ms** (NT16 `fc3b446c`) vs **2,28 ms** (controle `8ced7601`), além de coexistência idempotente do self-mount com `shadowmountplus.elf`.

## Arquivo local

Em `../_archive/helixsr-391-20261221/`, `ps5-vicefx/` preserva o Git independente com as alterações locais, `pre-import/` guarda os arquivos substituídos, `import.txt` lista os caminhos importados e `fsdiag/` guarda o protótipo suspenso de acesso a arquivos. Nenhum build ativo depende desse arquivo. Scripts históricos dentro de capturas privadas podem registrar os caminhos antigos. Use as ferramentas da raiz para testes novos.
