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
| legado `test_v2.c` | 4.310 / 6.587 = 65,43% | 3.554 / 7.116 = 49,94% |
| incremental oracle | 2.178 / 6.587 = 33,07% | 1.548 / 7.116 = 21,75% |
| fault matrix | 2.252 / 6.605 = 34,10% | 1.640 / 7.144 = 22,96% |
| core conformance | 88 / 6.587 = 1,34% | 59 / 7.116 = 0,83% |
| **api branch guards** | **1.907 / 6.587 = 28,95%** | **1.322 / 7.116 = 18,58%** |
| **internal guards** | **457 / 6.587 = 6,94%** | **384 / 7.116 = 5,40%** |
| **wire guards** | **70 / 6.587 = 1,06%** | **47 / 7.116 = 0,66%** |
| fuzz_certificate replay | 314 / 6.587 | 158 / 7.116 |
| fuzz_cache_manifest replay | 323 / 6.587 | 152 / 7.116 |
| fuzz_dep_json replay | 81 / 6.587 | 57 / 7.116 |
| fuzz_depfile replay | 1.829 / 6.587 | 1.130 / 7.116 |
| fuzz_msvc_json replay | 1.899 / 6.587 | 1.203 / 7.116 |
| fuzz_checkpoint replay | 1.287 / 6.587 | 975 / 7.116 |
| fuzz_cli replay | 162 / 6.587 | 150 / 7.116 |
| CLI recipe | 3.053 / 6.587 = 46,35% | 2.339 / 7.116 = 32,87% |
| **união** | **5.142 / 6.605 = 77,85%** | **4.544 / 7.144 = 63,61%** |

A união considera uma linha coberta se qualquer programa executou a linha;
branch é coberto se qualquer programa o tomou. O total de linhas/branches
diverge ligeiramente porque `fault_matrix.c` compila com
`SF_BUILD_TEST_FAULTS`, adicionando 18 linhas de hook ao header. Código específico
Windows está presente nos números desta execução.

### Evolução desde o primeiro baseline

| Métrica | Primeiro baseline (5 programas) | Após guards + replay de fuzz |
|---|---:|---:|
| Linhas | 4.387 / 6.137 = 71,48% | **5.142 / 6.605 = 77,85%** |
| Branches | 3.677 / 6.492 = 56,64% | **4.544 / 7.144 = 63,61%** |
| Branches ganhos | — | **+867 (+6,97 p.p.)** |
| Linhas ganhas | — | **+755 (+6,37 p.p.)** |

O teste legado isolado passou a 65,43% de linhas; os totais cresceram com as
correções de campo (novos ramos de validação e formatos C/D). A diferença principal para a
união vem agora de branch_guards e do replay dos parsers/fuzzers.

## Interpretação

- Cobertura de **linhas 77,85%** é razoável para um único header com backends
  Linux/macOS/Windows, distribuição, cache e explicação; **não** significa que
  78% dos comportamentos contractuais estão provados.
- Cobertura de **branches 63,61%** melhorou de 56,64%, mas ainda mostra muitos
  caminhos de erro, plataforma e combinações que a suíte atual não executa. É
  uma métrica de lacuna, não um selo de qualidade.
- `branch_guards.c` adiciona 1.907 linhas e 1.322 branches únicos cobertos;
  `internal_guards.c` adiciona 457 linhas/384 branches; replay de fuzz parsers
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
