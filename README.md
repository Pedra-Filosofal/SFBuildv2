# SFBuildv2 — ambiente de verificação e refatoração de testes

Esta pasta é o workspace de refatoração do ambiente de testes do SF Build v2.
O header de trabalho é `sf_build_v2.h` (cópia idêntica ao header validado em
`C:\Dev\SFBuild`, SHA-256 `1809031F2D32D49BA59A8C5DD50646E356CE853DAD190F76D759F9CEB93AB07D`).

## Ferramentas instaladas (2026-12-26)

Instalação portátil dentro de `toolchains\`; nenhum privilégio de administrador
foi necessário. As versões fixadas e os arquivos oficiais foram conferidos
contra o `digest` SHA-256 publicado pela API do GitHub.

| Ferramenta | Versão | Origem oficial | SHA-256 do artefato |
|---|---|---|---|
| Lean + Lake | 4.37.1 (`6be762c4573d467cf3159beda61a8e74cc269a36`) | `leanprover/lean4` tag `v4.37.1`, `lean-4.37.1-windows.zip` | `9D68C16E1B2C98CC7FFD6540FFAA1C4BC58CB0690263A7D7C892FE9D329DF463` |
| CBMC + ferramentas | 6.11.0 | `diffblue/cbmc` release `cbmc-6.11.0`, `cbmc-6.11.0-win64.msi` | `8DCB29C2E91329898ECDE5B79198DAD2F4B5EBC5CB6B7D15E892C4FE26C6EA53` |

Os arquivos de download foram removidos após extração; os hashes acima ficam
como registro de proveniência.

Layout:

```text
C:\Dev\SFBuildv2\
  sf_build_v2.h
  toolchains\
    lean-4.37.1-windows\bin\{lean.exe,lake.exe,...}
    cbmc-6.11.0\bin\{cbmc.exe,goto-analyzer.exe,goto-instrument.exe,...}
  tools\
    env.ps1          # dot-source para PATH/LEAN_HOME/CBMC_HOME nesta sessão
    env.cmd          # call para cmd.exe
    check-tools.ps1  # versões + smoke tests (Lean e CBMC)
  tests\
    smoke\LeanSmoke.lean
    smoke\cbmc_smoke.c
    smoke\cbmc_include_smoke.c
  README.md
```

Os diretórios `bin` das duas toolchains também foram acrescentados ao `PATH`
do usuário no Windows; terminais novos devem encontrar `lean`, `lake` e `cbmc`.
Para a sessão atual ou scripts, prefira fixar via:

```powershell
. C:\Dev\SFBuildv2\tools\env.ps1
lean --version
lake --version
cbmc --version
```

```bat
call C:\Dev\SFBuildv2\tools\env.cmd
```

Verificação de integridade e smoke:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File C:\Dev\SFBuildv2\tools\check-tools.ps1
```

## Notas operacionais

- **Lean:** o arquivo fonte deve ser salvo em UTF-8 **sem BOM**; BOM no início
  provoca `expected token` em `1:0`. O executável standalone inclui biblioteca,
  `lake` e táticas; o smoke prova `Nat.add_zero` e avalia `2 + 2` (`4`).
- **CBMC:** esta build Windows não inclui `goto-cc.exe` e procura `cl.exe` por
  padrão; sem MSVC, use `--gcc` para o pré-processador GCC. O smoke sem headers
  do sistema foi verificado com sucesso (`VERIFICATION SUCCESSFUL`). Headers
  MinGW completos como `<stddef.h>` ainda esbarram no parser CBMC desta versão;
  para harnesses de verificação formal, usar declarações mínimas próprias ou
  headers de stub do CBMC, evitando `<stdio.h>`/`<stdlib.h>` do MinGW.
- Não usar benchmarks com frequência; esta pasta ainda não tem harnesses de
  performance.

## Núcleo semântico formalizado (2026-12-26)

- `tests/formal/SFModel.lean`: modelo executável independente do núcleo `SF`
  (fases, residual abstrato, respostas de R/I/Q/P, eventos de liberação e
  chamada de P).
- 18 checkers fechados de domínio finito provados por `native_decide`:
  reuso só afirmativo e nunca sem histórico; `P` só após `begin pending` +
  `start` bem-sucedido, no máximo uma vez; `P` nunca em query; `start` só em
  READY; `collect` só em RUNNING; `collect` executado exige P=true, R afirmativo,
  Q(STABLE)=TRUE e I(COMPLETE)=TRUE; residual antigo liberado exatamente uma vez
  no sucesso e antigo/novo exatamente uma vez cada na falha; dispose em RUNNING
  recusa e preserva; dispose fora de RUNNING libera uma vez; take em RUNNING
  recusa; estado rejeitado não aceita start/collect; saída de `maintain` é
  coerente (nunca PENDING; erro → out NULL e sem residual; sucesso → residual
  entregue ao chamador).
- **Defeito real encontrado e corrigido:** `sf_begin` aceitava `s->Q == NULL`
  quando `history == NULL`, podendo retornar `READY`; `sf_start` depois recusava
  por falta de Q, violando o contrato “begin READY concede uma admissão a P”.
  `sf_begin` agora exige R, I, Q e release em todo descritor válido; P continua
  opcional para consultas. A correção foi aplicada em
  `C:\Dev\SFBuildv2\sf_build_v2.h` e espelhada em `C:\Dev\SFBuild\sf_build_v2.h`.
- `tests/formal/core_conformance.c`: harness C com ghost counters de tokens
  vivos/liberados e chamadas a P; cobre Q ausente, R falso com residual parcial,
  sem histórico, reuso afirmativo, Q UNKNOWN/FALSE/EVAL_ERROR, maintain sucesso,
  P falso, P ausente, Q(STABLE) falso, I após falso, query sem P, collect em
  IDLE e result_eq. Resultado: `core conformance OK`.

Execução:

```powershell
. C:\Dev\SFBuildv2\tools\env.ps1
lean C:\Dev\SFBuildv2\tests\formal\SFModel.lean          # exit 0; 18 checkers true
gcc -std=c11 -O2 -Wall -Wextra -Werror `
  C:\Dev\SFBuildv2\tests\formal\core_conformance.c -o C:\Dev\SFBuildv2\tests\formal\core_conformance.exe
C:\Dev\SFBuildv2\tests\formal\core_conformance.exe       # core conformance OK
```

### CBMC, oráculo diferencial e gate único (concluídos)

- `tests/cbmc/build_cbmc_harness.py` extrai o código real do núcleo de
  `sf_build_v2.h` (marcadores 1A/1B), substitui apenas tipos escalares por
  typedefs mínimos e anexa `core_harness_body.c`. CBMC 6.11 com
  `--gcc --unwind 10 --unwinding-assertions` verificou **0 de 592 propriedades
  falharam — VERIFICATION SUCCESSFUL**, cobrindo Q ausente, R com residual
  parcial, begin/reuse/pending/rejeição, collect sucesso/falha, maintain com
  P ausente/falso/verdadeiro, query, dispose e take, inclusive checagem de
  ponteiros/limites e contadores de liberação.
- `tests/oracle/run_differential.py`: oráculo executável independente em Python,
  BFS do domínio abstrato (6 estados abstratos, 3072 arestas de begin) e
  geração de vetores. `trace_runner.c` compila o header real e compara
  `BEGIN` exaustivo + `MAINT` aleatório: **4512 casos, 0 divergências**.
- **Gate permanente único:** `tools/run-formal-suite.ps1` executa Lean + C
  conformance + geração/CBMC + diferencial Python. Resultado final:
  `FORMAL SUITE OK` (exit 0).

## Primeiro gate horizontal: incremental × rebuild limpo (2026-12-26)

`tests/incremental/differential_oracle.c` exercita o motor real `sf_build`
através de `SF_Profile`/`SF_Step`, arquivos e processos reais, usando um helper
determinístico `map` (XOR por chave/índice de entrada) e DAGs aleatórios de
4–8 tarefas sobre 3 fontes editáveis.

Para cada cenário/cada mutação aleatória:

1. executa build incremental e exige sucesso;
2. executa imediatamente outro build sem mudanças e exige `SF_REUSED` com
   **zero eventos `SF_EVENT_START`**;
3. recria um diretório oráculo contendo apenas as fontes atuais (sem estado,
   checkpoint, cache ou produtos antigos), executa build limpo com o mesmo
   perfil/grafo e compara **todos os produtos demandados byte a byte**.

Cenários determinísticos: build inicial, no-op, edição de fonte, reescrita dos
mesmos bytes, corrupção de produto, remoção de produtor intermediário e mudança
de argumento/chave da ação.

Modelo aleatório: ações de editar fonte, reescrever/tocar fonte, apagar produto,
corromper produto e alterar chave/ação da tarefa. PRNG xorshift com semente
determinística (reportar seed/step/ação em falha).

Resultado da execução de qualificação:

```text
deterministic scenarios: 7 ok
model differential: seeds=20 steps=25 incremental_builds=520 noops_checked=500 clean_oracles=500 errors=0
DIFFERENTIAL ORACLE OK
```

Execução reproduzível:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File C:\Dev\SFBuildv2\tests\incremental\run-oracle.ps1 -Seeds 20 -Steps 25
```

O oráculo foi ampliado com cenários determinísticos estendidos:

- **múltiplas saídas por tarefa**: produtor `split` publica `out/m0` e `out/m1`;
  consumidores dependem de saídas distintas; corrupção/remoção de uma saída força
  reparo consistente de todas; edição de fonte propaga e no-op final reutiliza;
- **`SF_CONTENT`**: reescrever os mesmos bytes com novo timestamp reutiliza;
  mudar conteúdo executa e produz o resultado esperado;
- **`SF_EXISTS`**: mudar conteúdo mantendo existência reutiliza por contrato;
  corromper o produto força execução e regeneração;
- **`SF_STAMP`**: reescrita dos mesmos bytes com timestamp novo executa;
- **cache compartilhado**: build frio executa; remover saída e trocar para um
  estado novo restaura do cache com zero `START`; no-op seguinte retorna
  `SF_REUSED`.

Ainda fora do modelo aleatório: projeções não padrão no gerador, cache sob
corrupção no modelo, checkpoints antigos, falhas de processo e concorrência.

## Suíte funcional legada migrada e gate unificado (2026-12-26)

`tests/legacy/` contém cópia adaptada de `test_v2.c`, `test_v2.ps1` e
`test_v2.sh`: o script resolve o header pelo `SFBuildv2` em vez de duplicá-lo.
A suíte cobre os contratos funcionais e incrementais amplos já existentes
(perfis, cache, checkpoints, explicações, CLI, falhas etc.).

- Migração validada em `tests/legacy/test_v2.ps1 -Compiler gcc`: **exit 0**,
  `v2 OK`, `Passed default`, `Passed sf_build_v2.h`.
- O mesmo script no workspace novo passou também com `-Compiler clang`
  (21 s, exit 0) e `-Sanitize` (ASan+UBSan, 55 s, exit 0); logs em
  `tests/legacy/last-run-{gcc,clang,sanitize}.log`.
- `tools/run-full-suite.ps1` executa o gate formal + oráculo diferencial
  horizontal + suíte legada GCC. Validação reduzida (Seeds=2, Steps=3):
  **FULL SUITE OK**, exit 0. A qualificação do modelo continua sendo
  20 seeds × 25 steps: 520 builds incrementais, 500 no-ops, 500 oráculos
  limpos, zero erros.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File C:\Dev\SFBuildv2\tools\run-full-suite.ps1 -Seeds 20 -Steps 25
```

Validação final do objetivo ativo:

- suíte legada `-Profiles` (BASELINE/SPEED/MEMORY/BALANCED): exit 0, 88 s;
- suíte legada `-Matrix` (8 máscaras de busca × 4 reduções): exit 0, **32
  realizações `v2 OK`**, 355 s;
- `tools/run-full-suite.ps1 -Seeds 20 -Steps 25`: **FULL SUITE OK**, exit 0,
  199 s, registro em `tests/full-suite-final.log`;
- dentro desse gate: formal `VERIFICATION SUCCESSFUL`, diferencial do núcleo
  4512 casos/0 divergências, incremental 520 builds/500 no-ops/500 oráculos
  limpos/0 erros, suíte legada GCC `v2 OK`/`Passed default`/`Passed
  sf_build_v2.h`.

Logs adicionais: `tests/legacy/last-run-{profiles,matrix}.log`.

Nenhum bug novo do motor apareceu nesta etapa; todas as falhas observadas
durante a implementação foram do próprio harness e foram corrigidas. Ambientes
Não disponíveis localmente (MSVC real, macOS/Linux nativos, SSH real remoto)
permanecem fora da evidência executada; o contrato do código para eles não foi
promovido a suportado por estes testes.

## GitHub Actions: portabilidade em runners reais

O repositório local `C:\Dev\SFBuildv2` foi inicializado em `main` com o commit
inicial `178f438`, contendo apenas fontes/testes/workflow (toolchains, binários,
logs e diretórios temporários estão no `.gitignore`).

O workflow `.github/workflows/portability.yml` define:

- **Linux GCC e Clang:** oráculo incremental (`run-oracle.sh`), suíte legada
  funcional/incremental; no Clang também ASan+UBSan da suíte legada e do
  incremental;
- **macOS Apple Clang:** oráculo incremental, suíte legada e sanitizers;
- **Windows MSVC real (`windows-2025`):** localiza o toolchain via `vswhere`,
  compila/executa o harness do núcleo com `cl` e executa os testes nativos
  `--msvc-only` de `cl/link/lib`.

Os scripts POSIX foram adaptados para o layout `tests/legacy` (resolvem o header
na raiz) e `tests/incremental/run-oracle.sh` foi criado para os runners Unix.

**Execução real confirmada pelo usuário (2026-12-26):** o workflow passou nos
três conjuntos de runners — Linux (GCC e Clang, incluindo sanitizers),
macOS Apple Clang e Windows MSVC. O primeiro run macOS encontrou uma falha do
harness (`sf_copy_file` recebia `argv[0]` através do symlink `/var` →
`/private/var`); corrigido em `f837b42`, sem afrouxar a rejeição de symlinks do
produto, e o rerun passou. Valgrind não faz parte do workflow (é Linux-only e
foi cancelado por decisão do usuário).

Cobertura de ambientes agora comprovada em runners reais: Linux GCC/Clang,
ASan/UBSan no Linux, macOS Apple Clang e Windows MSVC real. Ainda não validado
em CI: SSH/distribuição remota real, fuzzers dos parsers, TSan nativo no Linux
(o laboratório local anterior permanece como evidência separada) e benchmarks
da versão final.

## Laboratório Linux local (QEMU TCG, sem admin) — resultados

Executado em `C:\Dev\SFBuildv2\.linux_lab` (artefatos locais ignorados pelo Git)
com o header atual. Relatório detalhado e comandos em
`tests/linux/RESULTS.md`.

- **TSan (header atual):** workflow completo e 4 threads × builds independentes:
  zero warnings, `WORKFLOW_DONE failures=0`, `RACE_STRESS_DONE bad=0`, status 0.
- **Valgrind 3.22.0 (Ubuntu 24.04 na VM):** `core_conformance` e
  `incremental_oracle 1 3`: zero errors, zero leaks, status 0. Necessário
  atualizar `libc6` e `libc6-dbg` para a mesma versão 2.39-0ubuntu8.14; a
  primeira tentativa com ld-linux mais antigo foi diagnosticada e corrigida no
  laboratório.
- **OpenSSH real 9.6p1 + distribuição:** `sshd` em `127.0.0.1:2222`, host key
  conhecida, autenticação por chave Ed25519. Workspace compartilhado e mapeado
  (bind mount local→`SF_Distributed.workspace`) passaram em build remoto,
  reuso, edição de entrada, `sf_verify` e falha `exit 3` propagada. Log contém
  sessões reais aceitas de root via 127.0.0.1.
- Scripts: `tests/linux/build_rootfs.py`, `init-valgrind.sh`, `init-ssh.sh`,
  harness `ssh_distributed.c`.

Limitação: TCG single-vCPU não substitui hardware nativo; Valgrind rodou nos
harnesses de núcleo/incremental; SSH foi loopback dentro da mesma VM.

## Fuzzing dos parsers

Workflow `.github/workflows/fuzz.yml` no runner Ubuntu com Clang
`-fsanitize=fuzzer,address,undefined`, corpus versionado e estes alvos:

- `fuzz_certificate` (180 s): certificado semântico completo;
- `fuzz_cache_manifest` (180 s): manifesto de cache;
- `fuzz_dep_json` (120 s): decoder lexical JSON/UTF-16;
- `fuzz_depfile` (180 s): `sfz_depfile` completo via `sf_build` e helper real;
- `fuzz_msvc_json` (180 s): schema externo + parser MSVC completo;
- `fuzz_checkpoint` (240 s): `sfz_load` completo com seeds A atual e legado v8;
- `fuzz_cli` (120 s): parser/validação de opções da CLI com `help` fixo.

Smokes locais Windows/ASan+UBSan passaram para todos os alvos (detalhes,
tamanhos e limitações em `tests/fuzz/README.md`). A execução coverage-guided
longa está configurada para GitHub Actions; precisa ser confirmada no runner.
As migrações antigas ainda têm seeds dirigidos no CI para v8/A; versões 5/6/7/
9/B continuam cobertas apenas pelos testes direcionados de migração.

O primeiro run real de libFuzzer no CI encontrou UB no harness `fuzz_cli`
(escrita de `argv[argc] = NULL` um índice após um array de 67 ponteiros quando
havia 64 tokens). Corrigido para `MAX_ARGS + 4`; o artefato minimizado foi
adicionado como seed de regressão `corpus/cli/regression-args-boundary` e o
alvo passou ASan/UBSan com o seed + 20.000 entradas locais.

## Injeção de falhas e crash recovery (2026-12-26)

`tests/faults/fault_matrix.c` compila o header real com `SF_BUILD_TEST_FAULTS`
(pontos de falha ausentes em builds normais) e passa por:

- falha antes/depois do rename de produto staged e de checkpoint;
- **crash real do processo** `_Exit(86)` antes/depois do rename do checkpoint,
  com recuperação no processo pai;
- falha de `_commit`/`fsync` do checkpoint, criação de temporário e lock;
- falha de publicação de blob/entry do cache (store é best-effort e não falha o
  build) e falha da primeira cópia de restauração com fallback de execução;
- cancelamento cooperativo com `keep-going`: apenas uma tarefa inicia, build
  retorna erro e nenhum checkpoint é promovido; próximo build converge;
- fonte mutada durante o build: reobservação rejeita aceitação; próximo build
  converge para o conteúdo novo.

Resultado: `FAULT MATRIX OK`, exit 0. Também disponível como
`tests/faults/run-faults.ps1`, `run-faults.sh`, etapa do
`tools/run-full-suite.ps1` e do job Linux/GCC no workflow de portabilidade.
Detalhes/limites em `tests/faults/README.md`.

## Fortalecimento formal (2026-12-26)

- **CI formal:** `.github/workflows/formal.yml` Ubuntu 24.04 com cache de
  `~/.cache/sf-formal`, downloads oficiais com SHA-256 fixado (Lean 4.37.1
  Linux e CBMC 6.11.0 Ubuntu 24.04) e `tests/formal/run-ci.sh` (3 arquivos Lean
  + C conformance + Python diferencial + CBMC).
- **BuildKernel.lean:** especificação formal construtiva do kernel puro de
  decisão — `CONTENT/STAMP/EXISTS`, `DEFAULT` por bytes, igualdade de ação,
  completude/staleness, motivos de reuso e reinspection/early cutoff. Provas:
  reuso exige completa, não-stale, ação e resultado iguais; cada gate falso
  impede reuso; cada projeção omite exatamente as propriedades certificadas;
  evidência pós-produtor ainda matching reutiliza.
- **Checkpoint.lean:** máquina formal de publicação/recovery com hipóteses de SO
  explícitas. Temporário parcial/lixo nunca é aceito; falha ou crash antes do
  replace mantém a versão antiga; depois do replace a nova é completa; falha de
  dir-fsync só admite antiga ou nova completa.
- **SFModel.lean:** 4 invariantes pequenas (`start`, `dispose`, `take`) agora
  são fechadas pelo `decide` do kernel; 14 checkers finitos grandes ainda usam
  `native_decide` (base de confiança documentada). `BuildKernel` e `Checkpoint`
  são totalmente construtivos, sem `native_decide`.
- **Limite explícito:** não há prova C↔Lean; a ligação é empírica em camadas
  (Lean/especificação → oráculo executável → CBMC/diferencial C → sistema).
  O motor especializado não executa o kernel Lean literalmente. Documento:
  `tests/formal/README.md`.
- **Conformidade direta C↔BuildKernel:** `build_kernel_conformance.c` chama
  funções reais `sfz_reuse_reason`, `sfz_matches`, `sfz_input_value` e
  `sfz_default_value`; `BuildKernelExport.lean` exporta a tabela do kernel e o
  orquestrador compara. **16 casos de Evidence + 1.620 casos de projeção,
  0 mismatches**. A conformidade encontrou duas diferenças da especificação
  inicial (arquivo ausente em CONTENT/EXISTS devolve marcador `stamp`) e o Lean
  foi corrigido. Continua sendo teste exaustivo finito, não prova mecânica de
  refinamento.

## Próximos passos previstos na refatoração

1. Oráculo executável independente (Python já instalado) e gerador de traces por
   BFS exaustivo + random walk, usado em testes diferenciais contra o C.
2. Harnesses CBMC com asserções de fase/ownership/chamadas para bounded model
   checking do núcleo C.
3. Integrar tudo como gate permanente de regressão, mantendo a suíte funcional
   existente em `C:\Dev\SFBuild` como oráculo de regressão até a migração.

## Cobertura quantificada

`tests/coverage/run_coverage.py` instrumenta GCC `--coverage -O0`, executa suíte
legada, oráculo incremental, matriz de falhas, core conformance, `branch_guards`
de entradas inválidas, replay dos sete alvos de fuzz e receita CLI real, e faz
união de linhas/branches pelo gcov. No Windows/GCC 16.2:

- união: **5.142/6.605 linhas = 77,85%**; **4.544/7.144 branches = 63,61%**;
- ganho sobre o primeiro baseline: **+755 linhas / +867 branches**;
- `branch_guards.c`: 1.907 linhas e 1.322 branches únicos cobertos;
- `internal_guards.c`: 457 linhas e 384 branches únicos (validation white-box);
- teste legado isolado: 65,43% de linhas / 49,94% de branches;
- relatório estruturado: `tests/coverage/windows-gcc.json`;
- interpretação e metodologia: `tests/coverage/README.md`.

A cobertura de branches mostra lacunas reais em caminhos de erro/plataforma. O
novo workflow `.github/workflows/coverage.yml` executa o mesmo script em Ubuntu
e publica `coverage-summary.json` como artefato.

## Correções de campo (2026-12-26)

Regressões dedicadas em `tests/regression/reported_fixes.c` (CI Linux/macOS):

- **Checkpoint compacto C/D:** componentes de descoberta são persistidos uma vez
  por grupo compartilhado; componentes locais ficam na tabela por tarefa.
  Checkpoints A/B antigos continuam legíveis. Um build de 64 tarefas × 1.024
  dependências gera ~94 KB em vez de ~2,9 MB só de diagnósticos.
- **Namespace estável:** o hash de lookup não inclui mais mtime/ctime/inode de
  diretório; arquivos com basename novo e não referenciado como `.txt` não
  invalidam o projeto, mas sombras de includes com basename já conhecido
  continuam invalidando (incluindo extensão arbitrária; ver SF-001 abaixo).
- **Sem acesso nulo:** `sfz_free` suporta `tasks == NULL` após falha inicial de
  `sfz_declare`; `sf_inspect`, `sf_clean` e `sf_analyze` com `workers=0` são
  cobertos sem UBSan.
- **Linker com flags:** a publicação staged usa a propriedade explícita
  `stage_program_link` e localiza o argumento de `-o`; `-lm` não desativa a
  preservação do executável anterior quando o linker falha.
- **Diagnósticos O(1) amortizado:** componentes atuais usam índice hash de
  `(coordenada, índice)`; inserir ocorrências repetidas não faz busca linear.
- **EXPLAIN correto:** `dirty` é atualizado antes de emitir o evento, então o
  primeiro build informa `SF_PENDING`, não `SF_REUSED`.
- **Ambiente por tarefa:** o ambiente padrão continua no fingerprint da tarefa,
  mas saiu do digest global de contexto; mudanças são atribuídas à coordenada
  `SF_COORD_ENVIRONMENT`.
- **Scheduler POSIX:** Linux usa `pidfd_open`+`poll` e macOS/BSD usa `kqueue`;
  o fallback de polling, quando o kernel não suporta esses recursos, é
  progressivamente espaçado.

## Backlog SF-001..SF-006 (2026-12-26)

- **SF-001:** removido o filtro fixo de extensões do namespace. Checkpoints E/F
  persistem o conjunto de basenames conhecidos; novo basename irrelevante é
  ignorado, mas um homônimo (`data`, `data.txt`, `data.cfg`) em diretório de
  maior prioridade invalida corretamente. Testado com cache de objetos.
- **SF-002:** `fputs` é verificado por `>= 0` em `put()` e na escrita de depfile
  da regressão; não há mais suposição de retorno zero.
- **SF-003:** o formato E/F interna componentes de descoberta em um dicionário
  global de registros e usa referências uint32 por grupo. Quando o volume
  auxiliar excede o orçamento de 16 MiB, a seção de diagnósticos é omitida
  inteira e o checkpoint essencial ainda é publicado. Cenários 1500×1024
  idênticos e 1500×(1023+1 exclusiva) passaram; este último gerou 31,55 MB.
- **SF-004:** `sfz_Group.old_comp` possui uma única cópia imutável dos
  componentes de descoberta; tarefas usam `old_shared` + índice hash. A carga
  de 1500×1024 caiu de pico RSS 76,5 MB para 18,6 MB (medição load-only).
- **SF-005:** `SF_Project.environment` permite projeção explícita para todas as
  tarefas; `NULL` mantém o padrão conservador, lista vazia exclui todas e lista
  nomeada observa só as escolhidas. O digest do ambiente é cacheado por
  época/política e a atribuição continua em `SF_COORD_ENVIRONMENT`.
- **SF-006:** índices hash para componentes atuais, históricos locais e
  compartilhados por grupo; `sfz_comp_find`/`sfz_explain_changed` não fazem
  mais varredura linear. Benchmark 2k..64k entradas em
  `tests/regression/benchmark_diagnostics.c` (64k: inserção ~6 ms, consulta
  atual/histórica ~1 ms) e troca da última entrada validada.
- Regressões novas em `tests/regression/backlog_fixes.c`; `run.sh` executa
  as duas suítes.

### Follow-up SF-003 / SF-005

- **Orçamento de diagnósticos sensível ao limite global:** o efetivo é
  `min(16 MiB, 64 MiB - bytes já escritos - checksum 32 - namespace - 4)`.
  `sfz_diagnostic_room` centraliza a conta; quando não cabe, a seção auxiliar é
  omitida e o checkpoint essencial é publicado. Teste de integração com limite
  reduzido (`650000` bytes) passou e gerou checkpoint de 537.278 bytes.
- **Cache de ambiente corrigido:** a chave guarda o início da lista, não o
  terminador; projeções com mesmo conteúdo (inclusive listas vazias distintas)
  compartilham digest/entrada. O cache e o digest padrão são zerados no começo
  de `sfz_accept`, antes da revalidação independente.

## SF-001 e SF-007 (2026-12-26)

- **SF-001 — dependências negativas de `__has_include`:** durante o walk do
  namespace, arquivos regulares são escaneados em busca de literais
  `__has_include("x")`/`<x>` e `__has_include_next`. O basename consultado é
  gravado no conjunto persistido G/H. Enquanto ausente ele não altera a
  identidade; quando é criado, o hash do namespace muda e os consumidores são
  invalidados. Regressão cobre incremental com e sem cache (1 → 2).
- **SF-007 — caminhos internados no checkpoint:** formato G/H adiciona um
  dicionário global de caminhos únicos e referências `uint32_t` por grupo.
  Checkpoints A..H continuam legíveis. Cenário de 1.500 tarefas semelhantes
  caiu de 31,5 MB para 13,2 MB; o caminho longo deixa de ser repetido por grupo.
