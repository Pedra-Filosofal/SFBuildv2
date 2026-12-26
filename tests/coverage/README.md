# Cobertura quantificada

`run_coverage.py` compila o header real com `gcc --coverage -O0 -g` em programas
independentes, executa todos e faz a **união por linha e por branch** dos
relatórios `gcov -b -c -p`. Não requer lcov; só GCC/gcov e Python.

Programas instrumentados:

1. suíte legada `test_v2.c` — processos auxiliares do próprio executável também
   gravam gcda e são agregados pelo gcov;
2. oráculo incremental `differential_oracle.c` — cenários estendidos + 2 seeds×4 steps;
3. matriz de falhas/crash `fault_matrix.c`;
4. `core_conformance.c` do núcleo genérico;
5. `branch_guards.c` — sondas de entradas inválidas para ramos de validação de
   API pública e de opções: ponteiros nulos, comandos inválidos, combinações
   ilegais de `SF_Options`, perfis, native projects, verify/certify/watch e
   validações de `SF_Unit`/`SF_NativeTarget`; também exercita o renderizador
   humano de todas as explicações (`SF_Why`/coordenadas);
6. `internal_guards.c` — validação white-box inicial de `sfz_declare`,
   descritores `SF_Distributed` e `sfz_stage_paths` (campos inválidos e overlap);
   também `sfz_c_object_policy`, entradas inválidas de declaração e `sfz_query`;
   `wire_guards.c` exercita `sfz_get32`/`sfz_getpath`/`sfz_getpath_reuse`:
   comprimentos zero/excessivos, overrun, NUL e crescimento do buffer reutilizável;
7. replay determinístico dos sete alvos de fuzz pelo `standalone_driver`:
   certificate (500 iterações), cache_manifest (500), dep_json (2.000),
   depfile (100, com helper real), msvc_json (100, com helper real),
   checkpoint (500), cli (5.000), mais os seeds versionados de cada corpus;
8. receita CLI real instrumentada — `plan`, `build -k --group-output`,
   `graph --current --local`, `build --explain`, mudança de config e `clean`;
   também executa 18 combinações inválidas de opções (`--launcher/--executor-id`,
   `--ssh/--worker`, `--group-output`, `--cache-objects`, `--color`, etc.).

## Resultado Windows/GCC 16.2 — 2026-12-26

Relatório estruturado: [`windows-gcc.json`](windows-gcc.json).

| Programa | Linhas do header | Branches tomados |
|---|---:|---:|
| legado `test_v2.c` | 4.090 / 6.260 = 65,34% | 3.380 / 6.658 = 50,77% |
| incremental oracle | 2.068 / 6.260 = 33,04% | 1.470 / 6.658 = 22,08% |
| fault matrix | 2.143 / 6.278 = 34,14% | 1.557 / 6.686 = 23,29% |
| core conformance | 88 / 6.260 = 1,41% | 59 / 6.658 = 0,89% |
| **api branch guards** | **1.863 / 6.260 = 29,76%** | **1.309 / 6.658 = 19,66%** |
| **internal guards** | **453 / 6.260 = 7,24%** | **384 / 6.658 = 5,77%** |
| **wire guards** | **70 / 6.260 = 1,12%** | **47 / 6.658 = 0,71%** |
| fuzz_certificate replay | 314 / 6.260 | 158 / 6.658 |
| fuzz_cache_manifest replay | 323 / 6.260 | 152 / 6.658 |
| fuzz_dep_json replay | 81 / 6.260 | 57 / 6.658 |
| fuzz_depfile replay | 1.703 / 6.260 | 1.067 / 6.658 |
| fuzz_msvc_json replay | 1.774 / 6.260 | 1.140 / 6.658 |
| fuzz_checkpoint replay | 1.129 / 6.260 | 798 / 6.658 |
| fuzz_cli replay | 162 / 6.260 | 150 / 6.658 |
| CLI recipe | 2.842 / 6.260 = 45,40% | 2.176 / 6.658 = 32,68% |
| **união** | **4.879 / 6.278 = 77,72%** | **4.310 / 6.686 = 64,46%** |

A união considera uma linha coberta se qualquer programa executou a linha;
branch é coberto se qualquer programa o tomou. O total de linhas/branches
diverge ligeiramente porque `fault_matrix.c` compila com
`SF_BUILD_TEST_FAULTS`, adicionando 18 linhas de hook ao header. Código específico
Windows está presente nos números desta execução.

### Evolução desde o primeiro baseline

| Métrica | Primeiro baseline (5 programas) | Após guards + replay de fuzz |
|---|---:|---:|
| Linhas | 4.387 / 6.137 = 71,48% | **4.879 / 6.278 = 77,72%** |
| Branches | 3.677 / 6.492 = 56,64% | **4.310 / 6.686 = 64,46%** |
| Branches ganhos | — | **+633 (+7,82 p.p.)** |
| Linhas ganhas | — | **+492 (+6,24 p.p.)** |

O teste legado isolado passou a 65,34% de linhas; os totais cresceram com as
correções de campo (novos ramos de validação e formatos C/D). A diferença principal para a
união vem agora de branch_guards e do replay dos parsers/fuzzers.

## Interpretação

- Cobertura de **linhas 77,72%** é razoável para um único header com backends
  Linux/macOS/Windows, distribuição, cache e explicação; **não** significa que
  78% dos comportamentos contractuais estão provados.
- Cobertura de **branches 64,46%** melhorou de 56,64%, mas ainda mostra muitos
  caminhos de erro, plataforma e combinações que a suíte atual não executa. É
  uma métrica de lacuna, não um selo de qualidade.
- `branch_guards.c` adiciona 1.863 linhas e 1.309 branches únicos cobertos;
  `internal_guards.c` adiciona 453 linhas/384 branches; replay de fuzz parsers
  cobre caminhos que os testes direcionados não atingem.
- A cobertura de branches do Windows não inclui caminhos `#ifndef _WIN32`; o
  workflow Linux pode gerar números diferentes por `#ifdef`.
- Instrumentação `-O0` e apenas GCC. O workflow de cobertura roda em Ubuntu e
  publica `coverage-summary.json` como artefato.

Execução:

```powershell
python C:\Dev\SFBuildv2\tests\coverage\run_coverage.py --output C:\Dev\SFBuildv2\tests\coverage\windows-gcc.json
```

```bash
python3 tests/coverage/run_coverage.py --output coverage-summary.json
```

Workflow: `.github/workflows/coverage.yml`. Os relatórios `.gcov`/gcda ficam no
diretório temporário e são removidos; apenas o JSON é publicado.
