# FSR4 Full e gravações Nontemporal

21/12/2026, base da59fdb. Experimento local. O canônico limpa as variáveis do teste. O empacotador mantém shaders e modelos privados em artifacts. O executável externo, o arquivo de pesos e o cabeçalho do Full formam uma combinação específica de cada perfil.

## O que mudou

O gerador identifica a última etapa das 12 variantes Full. Confere os IDs 34, 49 e 64 e segue o OpLoad de cada imagem até um binding do conjunto 0. Só aceita os três OpImageWrite de quatro palavras esperados. Acrescenta a máscara 0x4000, atualiza a contagem de palavras em cada variante, realinha o pacote e gera os offsets, o tamanho e o FNV do novo corpo. O pre e os 12 estágios intermediários continuam intactos.

- 38 grava recorrência. É a opção que evita marcar o histórico e a saída.
- 38,34 inclui a saída que o RCAS lê quando ativo.
- 33,34,38 inclui também o histórico que alimenta o RCAS.
- F4_NT_RCAS=1 recompila o RCAS para Vulkan 1.3 e marca apenas o binding 2. O RCAS é compartilhado. O arquivo do Lite permanece idêntico, mas a execução de RCAS do Lite pode mudar nesse módulo de teste. Use F4_NT_RCAS=0 para isolar o post.

A comparação inicial é entre o controle original e o candidato com todos os destinos marcados. Para atribuir diferenças ao RCAS, compare ainda o mesmo post com F4_NT_RCAS=0 e 1 enquanto o sharpening está ativo. Zere a gradação de cores e confira a contagem real de despachos quando quiser desligar o RCAS.

## Evidência local

- Cinco testes do gerador passaram com os ativos locais. Todos os 42 SPIR-V do Full foram verificados nos quatro pacotes, incluindo offsets e contagens. O controle reproduziu o cabeçalho e os dois pacotes originais byte a byte.
- spirv-val para Vulkan 1.3 e PSBC host passaram nos 54 módulos de teste, incluindo as nove variações de post e os três RCAS. O front-end avisou sobre Float16 e GroupNonUniformQuad. Uma declaração de capacidade não estabelece uso de instruções de subgrupo. O PSBC selecionou Wave32 para todos, com até 96 VGPRs alocados, 6144 bytes LDS e zero scratch. Use a versão de k_psbc_probe.c da árvore atual para ler VGPRs. Não há motivo para forçar Wave32 no Full nesta versão.
- O post manteve 13744 bytes. Cada máscara trocou exatamente 1, 2 ou 3 bits SLC, um por image_store escolhido (XOR 0x02000000). No RCAS as compilações Vulkan 1.1 e 1.3 sem NT deram o mesmo código. Com NT mudou um bit SLC em 2480 bytes.
- Em compilações separadas de host, a marca experimental de Fast FMA32 reduziu pre de 6168 a 5984 bytes, post de 13744 a 13640 e RCAS de 2480 a 2416. Tamanho de código não mede latência. Não incluímos a marca nos pacotes. Falta comparar numericamente os caminhos mu-law e RemoveMuLaw.
- Na RX 7800 XT, 24 execuções Vulkan da cadeia completa com Wave32, padrão sintético, reset, exposição fixa e jitter zero. Três máscaras e controle em cada linha. A saída RGBA16F coincidiu byte a byte nas 18 comparações. RCAS com sharpness 0,5 produziu imagem diferente do controle sem RCAS em todas as resoluções. O teste não mede o histórico no quadro seguinte, cintilação em movimento ou custo no console.

| Perfil | Entrada → saída | SHA-256 sem RCAS, prefixo | SHA-256 com RCAS, prefixo |
|---|---|---|---|
| P5h_33 | 720 → 1440 | 9e0d8427e2d1 | d563633f0b9a |
| P5h_q | 1080 → 1440 | 997cd21fe379 | 63f983fab0b3 |
| P5h_4u | 720 → 2160 | 885a34cb33d9 | b96642f21cdc |

## Reprodução local

WSL com o toolchain local no PATH. Defina PSBC_PROBE para o executável compilado de k_psbc_probe.c. PSBC_WAVE e PSBC_FAST opcionais recebem os dois compiladores do [ensaio K](k-bundle-replay.md).

```bash
python3 -B tools/helixsr/test_f4_nt.py --packs
python3 -B tools/helixsr/probe_f4_nt.py
HX_GRAPHICS_ONLY=1 HX_DEFAULT=1 HX_WAVE_COST=1 F4_NT_CONTROL=1 bash tools/helixsr/build_wave32.sh
HX_GRAPHICS_ONLY=1 HX_DEFAULT=1 HX_WAVE_COST=1 F4_NT=1 F4_NT_BINDINGS=33,34,38 F4_NT_RCAS=1 bash tools/helixsr/build_wave32.sh
```

Depois do probe, executar no Windows com Python e g++ UCRT64. O replay lê os shaders do F8 privado e aplica a transformação em memória. O teste de pacotes verifica os mesmos bytes nas tabelas geradas.

```powershell
python -B tools/helixsr/replay_f4_nt.py
```

## Módulos gráficos e próximo teste

O build HX_GRAPHICS_ONLY para em mod-native.elf. Não enviar esse módulo como se fosse um payload de lançamento. Os arquivos abaixo são privados e ficam em artifacts/f4-nt-test. Ambos os módulos instrumentados passaram em check_hx_region.py com 32624 KiB mapeados e 144 KiB de margem. O ELF canônico preexistente manteve 288 KiB. O pacote Lite tem SHA-256 iniciado por 96550e21dde7 em todos.

| Pasta | Full em bytes | SHA-256 do Full, prefixo | Tag do cache |
|---|---:|---|---|
| post0-33,34,38-rcas1-cost1 | 11122632 | 283689c91eff | dd296dee063a1b2b |
| post1-33,34,38-rcas1-cost1 | 11122676 | 629fbb93c3a4 | c0915eb4a1a3f7a2 |

## Resultado A/B/A no PS5 — REJEITADO (21/12/2026)

Testado em boot limpo no PS5 (`PPSA38500`, ShadowMount+ desligado, 3/3 ciclos de self-mount `nullfs` + unmount limpos, mesma resolução `1280x720 -> 2560x1440` `P5h_33`, FG OFF, Game TAA igual) comparando Controle A (`vicefx-f4-control-cost.elf` `818c2b4405904644`, `fsr4-f8-full.f4bin` `283689c91eff`) contra Candidato B (`vicefx-f4-nt-cost.elf` `aa74dae53f20e2b6`, `fsr4-f8-full.f4bin` `629fbb93c3a4`). Evidências em `artifacts/ps5ctl/f4-nt-aba/` (`pre/`, `run1-A/`, `run2-B/`, `run3-A/`).

| Cenário | Métrica | A1 (Controle) | B (NT + RCAS) | A2 (Controle) | Média A | Delta B − A |
|---|---|---:|---:|---:|---:|---:|
| **RCAS OFF** (`P5h_33`, 333 amostras HXC) | Total bloco FSR4 Full (`HXC gpu us`) | 4008,90 µs | 4035,00 µs | 4015,29 µs | 4012,10 µs | **+22,90 µs (+0,57%, pior)** |
| **RCAS OFF** | `stamped min` | 3988,39 µs | 4009,55 µs | — | 3988,39 µs | +21,16 µs (pior) |
| **RCAS OFF** | `dispatches p50` | 3973,54 µs | 3997,56 µs | — | 3973,54 µs | +24,02 µs (pior) |
| **RCAS OFF** | `barriers p50` | 30,43 µs | 29,88 µs | — | 30,43 µs | −0,55 µs (ruído) |
| **RCAS ON** (`MED s=0.70`, janelas 15 s) | `total avg` / `total min` | — | 4,427 / 4,36 ms | — | 4,438 / 4,34 ms | neutro / **+20 µs no piso (pior)** |
| **RCAS ON** | `f4_rcas` (`avg` / `min`) | — | 0,370 / 0,34 ms | — | 0,356 / 0,34 ms | **+14 µs / neutro** |

**Veredito: REJEITADO.** O dispersor A1↔A2 em RCAS OFF foi de apenas `6,39 µs`, enquanto o Candidato B regrediu `+22,90 µs` (`+0,57%`), e em RCAS ON o `f4_rcas` ficou neutro/pior (`+20 µs` no piso mínimo). Nontemporal no `post` e no `f4_rcas` do FSR4 Full **não será promovido** ao canônico; o controle original (`283689c91eff`) permanece como padrão.
