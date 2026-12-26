# Cobertura quantificada

`run_coverage.py` compila o header real com `gcc --coverage -O0 -g` em cinco
programas independentes, executa todos e faz a **união por linha e por branch**
dos relatórios `gcov -b -c -p`. Não requer lcov; só GCC/gcov e Python.

Programas instrumentados:

1. suíte legada `test_v2.c` (processos auxiliares do próprio executável também
   gravam gcda e são agregados pelo gcov);
2. oráculo incremental `differential_oracle.c` — cenários estendidos + 2 seeds×4 steps;
3. matriz de falhas/crash `fault_matrix.c`;
4. `core_conformance.c` do núcleo genérico;
5. receita CLI real instrumentada — `plan`, `build -k --group-output`,
   `graph --current --local`, `build --explain`, mudança de config e `clean`.

## Resultado Windows/GCC 16.2 — 2026-12-26

Relatório estruturado: [`windows-gcc.json`](windows-gcc.json).

| Programa | Linhas do header | Branches tomados |
|---|---:|---:|
| legado `test_v2.c` | 3.980 / 6.119 = **65,04%** | 3.273 / 6.464 = 50,63% |
| incremental oracle | 2.010 / 6.119 = 32,85% | 1.429 / 6.464 = 22,11% |
| fault matrix | 2.077 / 6.137 = 33,84% | 1.506 / 6.492 = 23,20% |
| core conformance | 88 / 6.119 = 1,44% | 59 / 6.464 = 0,91% |
| CLI recipe | 2.683 / 6.119 = 43,85% | 2.005 / 6.464 = 31,02% |
| **união** | **4.387 / 6.137 = 71,48%** | **3.677 / 6.492 = 56,64%** |

A união considera uma linha coberta se qualquer programa executou a linha;
branch é coberto se qualquer programa o tomou. O total de linhas/branches
diverge ligeiramente porque `fault_matrix.c` compila com
`SF_BUILD_TEST_FAULTS`, adicionando 18 linhas de hook ao header. Código específico
Windows está presente nos números desta execução.

## Interpretação

- Cobertura de **linhas 71,48%** é razoável para um único header com backends
  Linux/macOS/Windows, distribuição, cache e explicação; **não** significa que
  71% dos comportamentos contractuais estão provados.
- Cobertura de **branches 56,64%** mostra que ainda há muitos caminhos de erro,
  plataforma e combinações que a suíte atual não executa. É uma métrica de
  lacuna, não um selo de qualidade.
- Cobertura de linha do teste legado sozinho (65,04%) confirma que os outros
  harnesses adicionam ~6,4 pontos percentuais de linhas do header.
- Instrumentação `-O0` e apenas GCC/Windows: números Linux/macOS podem variar
  por `#ifdef`. O workflow de cobertura roda em Ubuntu e publica o JSON
  equivalente como artefato.

Execução:

```powershell
python C:\Dev\SFBuildv2\tests\coverage\run_coverage.py --output C:\Dev\SFBuildv2\tests\coverage\windows-gcc.json
```

```bash
python3 tests/coverage/run_coverage.py --output coverage-summary.json
```

Workflow: `.github/workflows/coverage.yml`. Os relatórios `.gcov`/gcda ficam no
diretório temporário e são removidos; apenas o JSON é publicado.
