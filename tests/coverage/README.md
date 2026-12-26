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
| legado `test_v2.c` | 4.252 / 6.501 = 65,41% | 3.498 / 6.968 = 50,20% |
| incremental oracle | 2.147 / 6.501 = 33,03% | 1.525 / 6.968 = 21,89% |
| fault matrix | 2.221 / 6.519 = 34,07% | 1.616 / 6.996 = 23,10% |
| core conformance | 88 / 6.501 = 1,35% | 59 / 6.968 = 0,85% |
| **api branch guards** | **1.886 / 6.501 = 29,01%** | **1.315 / 6.968 = 18,87%** |
| **internal guards** | **457 / 6.501 = 7,03%** | **384 / 6.968 = 5,51%** |
| **wire guards** | **70 / 6.501 = 1,08%** | **47 / 6.968 = 0,67%** |
| fuzz_certificate replay | 314 / 6.501 | 158 / 6.968 |
| fuzz_cache_manifest replay | 323 / 6.501 | 152 / 6.968 |
| fuzz_dep_json replay | 81 / 6.501 | 57 / 6.968 |
| fuzz_depfile replay | 1.786 / 6.501 | 1.106 / 6.968 |
| fuzz_msvc_json replay | 1.858 / 6.501 | 1.181 / 6.968 |
| fuzz_checkpoint replay | 1.231 / 6.501 | 903 / 6.968 |
| fuzz_cli replay | 162 / 6.501 | 150 / 6.968 |
| CLI recipe | 2.999 / 6.501 = 46,13% | 2.294 / 6.968 = 32,92% |
| **união** | **5.084 / 6.519 = 77,99%** | **4.486 / 6.996 = 64,12%** |

A união considera uma linha coberta se qualquer programa executou a linha;
branch é coberto se qualquer programa o tomou. O total de linhas/branches
diverge ligeiramente porque `fault_matrix.c` compila com
`SF_BUILD_TEST_FAULTS`, adicionando 18 linhas de hook ao header. Código específico
Windows está presente nos números desta execução.

### Evolução desde o primeiro baseline

| Métrica | Primeiro baseline (5 programas) | Após guards + replay de fuzz |
|---|---:|---:|
| Linhas | 4.387 / 6.137 = 71,48% | **5.084 / 6.519 = 77,99%** |
| Branches | 3.677 / 6.492 = 56,64% | **4.486 / 6.996 = 64,12%** |
| Branches ganhos | — | **+809 (+7,48 p.p.)** |
| Linhas ganhas | — | **+697 (+6,51 p.p.)** |

O teste legado isolado passou a 65,41% de linhas; os totais cresceram com as
correções de campo (novos ramos de validação e formatos C/D). A diferença principal para a
união vem agora de branch_guards e do replay dos parsers/fuzzers.

## Interpretação

- Cobertura de **linhas 77,99%** é razoável para um único header com backends
  Linux/macOS/Windows, distribuição, cache e explicação; **não** significa que
  78% dos comportamentos contractuais estão provados.
- Cobertura de **branches 64,12%** melhorou de 56,64%, mas ainda mostra muitos
  caminhos de erro, plataforma e combinações que a suíte atual não executa. É
  uma métrica de lacuna, não um selo de qualidade.
- `branch_guards.c` adiciona 1.886 linhas e 1.315 branches únicos cobertos;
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
