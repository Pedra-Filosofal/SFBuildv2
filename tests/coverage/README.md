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
| legado `test_v2.c` | 3.981 / 6.119 = 65,06% | 3.274 / 6.464 = 50,65% |
| incremental oracle | 2.010 / 6.119 = 32,85% | 1.429 / 6.464 = 22,11% |
| fault matrix | 2.077 / 6.137 = 33,84% | 1.506 / 6.492 = 23,20% |
| core conformance | 88 / 6.119 = 1,44% | 59 / 6.464 = 0,91% |
| **api branch guards** | **1.844 / 6.119 = 30,14%** | **1.294 / 6.464 = 20,02%** |
| **internal guards** | **450 / 6.119 = 7,35%** | **381 / 6.464 = 5,89%** |
| **wire guards** | **70 / 6.119 = 1,14%** | **47 / 6.464 = 0,73%** |
| fuzz_certificate replay | 314 / 6.119 | 158 / 6.464 |
| fuzz_cache_manifest replay | 323 / 6.119 | 152 / 6.464 |
| fuzz_dep_json replay | 81 / 6.119 | 57 / 6.464 |
| fuzz_depfile replay | 1.643 / 6.119 | 1.029 / 6.464 |
| fuzz_msvc_json replay | 1.715 / 6.119 | 1.105 / 6.464 |
| fuzz_checkpoint replay | 1.080 / 6.119 | 719 / 6.464 |
| fuzz_cli replay | 162 / 6.119 | 150 / 6.464 |
| CLI recipe | 2.728 / 6.119 = 44,58% | 2.071 / 6.464 = 32,04% |
| **união** | **4.742 / 6.137 = 77,27%** | **4.170 / 6.492 = 64,23%** |

A união considera uma linha coberta se qualquer programa executou a linha;
branch é coberto se qualquer programa o tomou. O total de linhas/branches
diverge ligeiramente porque `fault_matrix.c` compila com
`SF_BUILD_TEST_FAULTS`, adicionando 18 linhas de hook ao header. Código específico
Windows está presente nos números desta execução.

### Evolução desde o primeiro baseline

| Métrica | Primeiro baseline (5 programas) | Após guards + replay de fuzz |
|---|---:|---:|
| Linhas | 4.387 / 6.137 = 71,48% | **4.742 / 6.137 = 77,27%** |
| Branches | 3.677 / 6.492 = 56,64% | **4.170 / 6.492 = 64,23%** |
| Branches ganhos | — | **+493 (+7,59 p.p.)** |
| Linhas ganhas | — | **+355 (+5,79 p.p.)** |

O teste legado isolado permanece 65,04% de linhas; a diferença principal para a
união vem agora de branch_guards e do replay dos parsers/fuzzers.

## Interpretação

- Cobertura de **linhas 77,27%** é razoável para um único header com backends
  Linux/macOS/Windows, distribuição, cache e explicação; **não** significa que
  74% dos comportamentos contractuais estão provados.
- Cobertura de **branches 64,23%** melhorou de 56,64%, mas ainda mostra muitos
  caminhos de erro, plataforma e combinações que a suíte atual não executa. É
  uma métrica de lacuna, não um selo de qualidade.
- `branch_guards.c` adiciona 1.844 linhas e 1.294 branches únicos cobertos;
  `internal_guards.c` adiciona 450 linhas/381 branches; replay de fuzz parsers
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
