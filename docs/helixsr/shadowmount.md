# Self-mount no sandbox do jogo (remoção da dependência do ShadowMount+)

Implementado em 21/12/2026 na árvore canônica `ps5-helixsr` (`native/one/sandbox_mount.h`, `native/one/sandbox_mount.inc`), integrado a `native/one/ps5fg.c`, `native/m2r/m2inj.c`, `native/m3b3/m3b3c.c` e `native/auto/ps5fg_auto.c`.

## Por que o ShadowMount+ era necessário

O ViceFX/HelixSR nunca chamou o ShadowMount+ diretamente. Os payloads privilegiados (`ps5fg.elf`, `ps5fg_auto.elf`) sempre acessam `/data`, mas o processo do jogo (`eboot.bin`) roda dentro do sandbox FreeBSD/Prospero (`/mnt/sandbox/<TITLE_ID>_<NNN>/`), onde `/data` não está montado por padrão em diversos firmwares/jailbreaks. Sem `/data` visível ao jogo, falham a leitura de `module.img` (`threadblob.c`, código 3), `stage.img` (`stage.c`), os modelos BYOF (`.hxbin`/`.f4bin`), `Lossless.dll`, o cache de shaders, os switches do menu e os logs/marcadores.

## Layout canônico de pastas no PS5 (BYOF estrito)

Nenhum modelo neural nem `Lossless.dll` é embutido no ELF. O payload garante a criação e permissões (`0777` para leitura/escrita pelo processo do jogo) das pastas canônicas em `/data`:

| Caminho canônico | Finalidade |
|---|---|
| `/data/helixsr/` | Modelos BYOF externos trazidos pelo usuário (`model-e-w32-*.hxbin`, `model-e-*.hxbin`, `fsr4-f8-lite.f4bin`, `fsr4-f8-full.f4bin`, futuro `model-k-*.hxbin`) |
| `/data/ps5-lsfg/` | Imagem relocada `module.img` (carregamento in-process) e `Lossless.dll` do usuário |
| `/data/ps5-fg/` | `settings.txt`, `settings.applied`, `report.zip`, `codemem.txt`, `stage.img` e estado de mount `sandbox-mount.txt` |
| `/data/ps5-framegen-cache/` | Cache em disco de shaders Vulkan compilados (`shader_cache.h`) |
| `/data/ps5-framegen-logs/` | Logs (`ps5-fg-loader.txt`, `ps5-fg-auto.txt`, `ps5-worker.txt`, `ps5-fsr4-f4.txt`) e marcadores/IPC (`ps5-lsfg-ok.txt`, `ps5-lsfg-run.txt`, `ps5-fg-sensors.txt`) |
| `/data/ps5-fg-presets/` | Presets salvos pelo usuário no menu |
| `/data/ps5-fg-patches/` | Patches XML do usuário |
| `/data/ps5-fg-compare/` | Capturas de comparação |
| `/data/ps5-fg-*` | ~100+ switches do menu e diagnósticos mantidos na raiz de `/data` por compatibilidade total |

## Decisão técnica e funcionamento do self-mount

**Decisão:** montar `/data` diretamente em `/mnt/sandbox/<TITLE_ID>_<NNN>/data` via `nmount("nullfs")` a partir do processo privilegiado do payload, em vez de montar 7+ subpastas isoladas ou alterar `fd_rdir` do jogo.

- Mantém `/app0` e o sandbox do jogo 100% intactos (evita quebrar `param.json` e o streaming de assets do jogo).
- Preserva 100% de compatibilidade com todos os switches `/data/ps5-fg-*`, BYOF, `Lossless.dll`, `shader_cache.h`, `ps5ctl.py` e `OnionHEN/config.ini`, sem acrescentar nenhum byte ao módulo in-game (região fixa de 32 MiB).
- Um único ponto de montagem garante atomicidade, verificação simples de idempotência e desmontagem limpa em um único `unmount()`.

### Fluxo de execução

1. **Limpeza de órfãos na partida:** `ps5fg.c` e `ps5fg_auto.c` leem `/data/ps5-fg/sandbox-mount.txt` logo após `raise_rights()`. Se existir um mount próprio (`owned 1`) de um PID encerrado, desmontam com `unmount(path, 0)` (fallback `MNT_FORCE`) e removem o arquivo de estado.
2. **Descoberta dinâmica do sandbox:** assim que `m2inj.c` detecta o PID do jogo (antes de `stage.img` e de `module.img`), `sb_mount_for_game(pid)` extrai o `title_id` via `sceKernelGetAppInfo(pid)` e varre `getmntinfo()` pelo ponto de montagem `/mnt/sandbox/<TITLE_ID>_<SUFFIX>/app0` (pegando a última ocorrência em ordem do `mountlist` FreeBSD, com fallback para `/pfsmnt` e `/download0`). Também é revalidado de forma idempotente antes de `m3b3c_main()`.
3. **Coexistência idempotente:** se `<SANDBOX_ROOT>/data` já estiver presente em `getmntinfo()` (ex.: ShadowMount+ ou etaHEN ativos), o payload não remonta, marca `owned = 0` e apenas registra o mount externo + resultado do probe R/W.
4. **Montagem e verificação R/W:** o payload eleva temporariamente apenas o próprio processo (`uid=0`, `prison0`, `rootvnode`, restaurando em seguida), garante as pastas canônicas em `/data` (`0777`), cria `<SANDBOX_ROOT>/data` se ausente, chama `nmount` (`fstype=nullfs`, `fspath=<SANDBOX_ROOT>/data`, `target=/data`, `errmsg`), executa um probe de leitura e escrita bidirecional (`/data/ps5-fg/.sb-probe*` ↔ `<SANDBOX_ROOT>/data/ps5-fg/.sb-probe*`) e grava `sandbox-mount.txt`.
5. **Desmontagem limpa ao encerrar o jogo:**
   - Em modo standalone (`ps5fg.elf`), `sensors_loop` / `sb_cleanup_on_exit` desmonta `<SANDBOX_ROOT>/data` assim que o PID do jogo encerra (ou imediatamente se o módulo não chegou a carregar).
   - Em modo residente (`ps5fg_auto.elf`), o auto-launcher vigia o PID a cada 250 ms e executa `sb_cleanup_orphan(0)` imediatamente ao fechamento do jogo, protegendo o `SceShellCore` contra mounts presos durante fechamento/suspensão.
6. **Diagnóstico:** todas as etapas vão para `ps5-fg-loader.txt` / `klog` sob o prefixo `sandbox mount:`. Para A/B ou diagnóstico, criar `/data/ps5-fg-no-selfmount` desativa o self-mount.

## Testes e validação no PS5

- **Teste host (ASan + UBSan):** `bash native/one/tests/run_sandbox_mount_test.sh` (61/61 checks PASS) valida extração dinâmica de `title_id`, descoberta de sandbox (`/app0`, múltiplas instâncias `_000`/`_001`, fallback `/pfsmnt`), coexistência com mount externo, validação estrita de segurança de caminhos (`/mnt/sandbox/<comp>/data`) e round-trip/rejeição de `sandbox-mount.txt`.
- **Validação definitiva no PS5 em boot limpo SEM ShadowMount+ (21/12/2026, ELF canônico `9b390a51`, 3/3 ciclos completos PIDs `100` / `120` / `140`, evidências + `klog` em `artifacts/ps5ctl/selfmount-cleanboot/`):**
  - Confirmado `shadowmountplus.elf` ausente em `/proc` (`88` processos no boot limpo).
  - Em **todos os 3 ciclos**, o payload criou `/mnt/sandbox/PPSA38500_000/data` (`owned 1`, `created_dir 1`), executou `nmount("nullfs")` com sucesso e validou R/W bidirecional:
    ```text
    sandbox mount: source /data mode 0777 uid 0 gid 0
    sandbox mount: discovered /mnt/sandbox/PPSA38500_000 for pid 100 (PPSA38500, anchor /app0 from <src0>:/mnt/sandbox/pfsmnt/PPSA38500-app0 <src1>:/mnt/sandbox/PPSA38500_000/app0)
    sandbox mount: OK - nullfs /data -> /mnt/sandbox/PPSA38500_000/data (R/W verified through /mnt/sandbox/PPSA38500_000/data)
    ```
  - Carga completa sem ShadowMount+: `module loader returned 0`, zero veredito 5, `Lossless.dll` externo, `fsr4-f8-lite.f4bin` + `fsr4-f8-full.f4bin`, 6/6 pacotes Wave32 NT16, `HX_1440aa` 20/20 cache em `184–187 ms`, `HX_1440p` 16/16 cache em `10–30 ms` (`HX W32 verified phase 0/1/2`, `2,10–2,14 ms avg`, `49,2–49,7 fps`, zero build fails/resets estáveis).
  - Desmontagem limpa em **todos os 3 ciclos** (sem `MNT_FORCE`) **antes** do `SceLncService::EndAppMount` (`17–18 ms`), removendo `/data/ps5-fg/sandbox-mount.txt` e deixando zero sandboxes/processos/locks residuais e zero `CE-108255-1` / `SYSTEM_SUSPEND_BLOCK_TIMEOUT_ASYNC` no `klog`:
    ```text
    sandbox mount: unmounted /mnt/sandbox/PPSA38500_000/data (game closed)
    ```
- **Validação de coexistência idempotente com ShadowMount+ (21/12/2026, 3 ciclos PIDs `256` / `278` / `301`, `artifacts/ps5ctl/selfmount-nt16-night01/`):** quando `shadowmountplus.elf` já está ativo, o self-mount detecta `external nullfs from /data`, valida R/W e reutiliza (`reusing without remounting`, `owned 0`) sem dupla montagem e sem desmontar o mount de terceiros.
- **Status:** remoção da dependência do ShadowMount+ **100% comprovada em hardware PS5**.
