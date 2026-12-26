# Gate formal — escopo, refinamento e hipóteses

## Artefatos

| Arquivo | Conteúdo | Base de prova |
|---|---|---|
| `SFModel.lean` | núcleo genérico `SF`: fases, callbacks, residual abstrato, P/release | 14 checkers finitos por `native_decide`; 4 `start`/`dispose`/`take` por `decide` do kernel; `resultEq` por `rfl` |
| `BuildKernel.lean` | kernel puro de decisão do build: projeções, igualdade de ação, completude/estaleness, motivo de reuso, reinspection/early cutoff | provas construtivas (`rfl`/`simp`), sem `native_decide` |
| `Checkpoint.lean` | publicação atômica e recuperação de checkpoint: temporário, replace, crash antes/depois, ambiguidade de dir-fsync | provas construtivas |
| `BuildKernelExport.lean` | exporta decisões do kernel Lean para confronto | executável Lean |
| `build_kernel_conformance.c` | chama diretamente `sfz_reuse_reason`, `sfz_matches`, `sfz_input_value`, `sfz_default_value` reais | teste exaustivo finito |
| `run_build_kernel_conformance.py` | compara saída C com a exportação Lean | orquestrador diferencial |
| `core_conformance.c` | conformidade C do núcleo genérico com ghost ownership | teste empírico |
| `tests/cbmc/` + `tests/oracle/` | CBMC e diferencial Python×C | teste empírico/bounded |

`BuildKernel.lean` formaliza a **especificação pura** das decisões que o motor
especializado implementa: `observe` para `SF_CONTENT`/`SF_STAMP`/`SF_EXISTS`,
`SF_DEFAULT` por bytes, `actionMatches`, `reuseReason`, `reused`, e o caminho de
reinspection do consumidor após produtor. As provas mostram que completude,
ausência de staleness, igualdade de ação e resultado são necessárias e
suficientes para o gate; cada projeção ignora exatamente as propriedades
omitidas; evidência matching reutiliza; qualquer gate falso impede reuso.

Conformidade real C ↔ Lean: o alvo C compila o header real e chama diretamente
as funções puras `sfz_reuse_reason`, `sfz_matches`, `sfz_input_value` e
`sfz_default_value`; o exportador Lean gera a tabela correspondente. São
**16 combinações de Evidence** e **1.620 casos de igualdade de observações
projetadas** (5 projeções × 18×18 valores). Resultado:

```text
BUILD KERNEL CONFORMANCE OK reuse_cases=16 projection_cases=1620 lines=1636 mismatches=0
```

Essa conformidade encontrou duas diferenças da primeira especificação e o Lean
foi corrigido para refletir o C: para arquivo ausente (`present=false`),
`CONTENT` e `EXISTS` retornam o marcador `stamp` (o C usa `sfz_value` e
`SF_EXISTS` assim), não um valor constante; completude/missing continua
impedindo reuso. É teste exaustivo de domínio finito, não prova mecânica de
refinamento.

`Checkpoint.lean` assume explicitamente as primitivas do SO: escrita/fsync de
temporário pode falhar ou deixar lixo privado; o caminho principal só muda por
um replace atômico; replace bem-sucedido publica um arquivo completo e falha
preserva o antigo; sobra de temporário é ignorada; crash libera locks; após
rename antes do dir-fsync a observação é antiga OU nova completa, nunca parcial.
Sob essas hipóteses, a versão recuperada é sempre completa e apenas o novo
checkpoint publicado pode ser aceito como evidência nova.

## Refinamento em camadas — o que está provado e o que é empírico

```text
L0  modelo/especificação Lean abstrata
      SFModel, BuildKernel, Checkpoint
        │  (não há prova de refinamento automática C ↔ Lean)
L1  especificação executável independente
      Python oracle, Lean executable/bool checkers
        │  diferencial e conformidade
L2  implementação C real
      GCC/Clang, ASan/UBSan, CBMC bounded harness do núcleo genérico
        │  testes de sistema
L3  motor completo/adaptadores/CLI
      suíte legada, oráculo incremental×rebuild limpo, TSan, Valgrind,
      SSH/mapped real, injeção de falhas e crash real
```

**Limite explícito:** a ligação final C ↔ Lean é empírica, não uma prova de
refinamento. O modelo Lean do núcleo é independente; o CBMC verifica asserções
do harness extraído com `--unwind 10`; o oráculo diferencial compara traços. O
`sfz_*` especializado **não executa** literalmente `BuildKernel.lean`. A
formalização do kernel de build é uma especificação matemática que deve ser
confrontada por testes de conformidade/diferencial; ainda não existe prova de
que cada função C (fingerprint completo, cutoff, persistência) refina a
especificação. A tabela C↔Lean cobre diretamente `reuseReason` e igualdade
observada das projeções; essa ligação é exaustiva no domínio finito testado,
mas não é prova de refinamento mecânica.

## Base de confiança

- `SFModel.lean`: redução kernel `decide` para gate de `start`, `dispose` e
  `take` (4 teoremas) e `rfl` para `resultEq`. As 14 verificações finitas
  restantes usam `native_decide`, portanto confiam na avaliação nativa do
  compilador Lean, não em redução passo a passo do kernel.
- `BuildKernel.lean` e `Checkpoint.lean`: nenhuma ocorrência de `native_decide`
  ou axioma adicional; apenas kernel/táticas construtivas usuais.
- CBMC não é prova de todo o header: verifica as asserções do harness gerado
  a partir do código real entre marcadores 1A/1B com entradas não determinísticas.
- Fatos de BLAKE2b, atomicidade/durabilidade do SO, filesystem e libc não são
  provados; são hipóteses/contrapartes de confiança documentadas.

## CI

`.github/workflows/formal.yml` executa em Ubuntu 24.04:

1. cache de `~/.cache/sf-formal/lean-4.37.1` e `~/.cache/sf-formal/cbmc-6.11.0`;
2. download oficial com SHA-256 fixado em cache miss:
   - Lean `v4.37.1` `lean-4.37.1-linux.tar.zst` `dd354d8f…3bea1`;
   - CBMC `6.11.0` `ubuntu-24.04-cbmc-6.11.0-Linux.deb` `b3721aa5…1ac8`;
3. `bash tests/formal/run-ci.sh`: Lean (3 arquivos), GCC conformance,
   Python diferencial 4.512 casos, CBMC 592 propriedades.

O workflow formal ainda precisa ser executado no GitHub. Localmente o gate
`tools/run-formal-suite.ps1` roda os três Lean + C + CBMC + Python.

## Próximos passos de refinamento

1. Extrair/formalizar a especificação executável de `sfz_fingerprint_project`
   (hoje o kernel Lean é uma especificação independente menor). O teste
   diferencial direto C↔Lean já cobre `sfz_reuse_reason` e observações das
   projeções; early cutoff de sistema é coberto pelo oráculo incremental.
2. Criar mais traces de decisões reais (motivos/eventos de early cutoff) para
   confrontar o kernel além das funções puras já comparadas.
3. Se desejado, provar em Lean ou CBMC anotado que as funções C correspondentes
   refinam `actionMatches`, `reuseReason` e a máquina de checkpoint. Hoje isso
   permanece como trabalho futuro, não como afirmação de verificação completa.
4. Reduzir `native_decide` no SFModel, trocando checkers grandes por provas
   estruturais ou decomposições menores com `decide` do kernel.
