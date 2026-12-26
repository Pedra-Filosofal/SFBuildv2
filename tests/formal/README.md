# Gate formal — escopo, refinamento e hipóteses

## Artefatos

| Arquivo | Conteúdo | Base de prova |
|---|---|---|
| `SFModel.lean` | núcleo genérico `SF`: fases, callbacks, residual abstrato, P/release | 14 checkers finitos por `native_decide`; 4 `start`/`dispose`/`take` por `decide` do kernel; `resultEq` por `rfl` |
| `BuildKernel.lean` | kernel puro de decisão do build: projeções, igualdade de ação, completude/estaleness, motivo de reuso, reinspection/early cutoff | provas construtivas (`rfl`/`simp`), sem `native_decide` |
| `Checkpoint.lean` | publicação atômica e recuperação de checkpoint: temporário, replace, crash antes/depois, ambiguidade de dir-fsync | provas construtivas |
| `core_conformance.c` | conformidade C do núcleo genérico com ghost ownership | teste empírico |
| `tests/cbmc/` + `tests/oracle/` | CBMC e diferencial Python×C | teste empírico/bounded |

`BuildKernel.lean` formaliza a **especificação pura** das decisões que o motor
especializado implementa: `observe` para `SF_CONTENT`/`SF_STAMP`/`SF_EXISTS`,
`SF_DEFAULT` por bytes, `actionMatches`, `reuseReason`, `reused`, e o caminho de
reinspection do consumidor após produtor. As provas mostram que completude,
ausência de staleness, igualdade de ação e resultado são necessárias e
suficientes para o gate; cada projeção ignora exatamente as propriedades
omitidas; evidência matching reutiliza; qualquer gate falso impede reuso.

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
que cada função C refina a especificação.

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
   (hoje o kernel Lean é uma especificação independente menor).
2. Criar teste de conformidade C↔BuildKernel com traces de decisões reais
   (motivos MATCH/CHANGED/STALE/MISSING e early cutoff) para reduzir a distância.
3. Se desejado, provar em Lean ou CBMC anotado que as funções C correspondentes
   refinam `actionMatches`, `reuseReason` e a máquina de checkpoint. Hoje isso
   permanece como trabalho futuro, não como afirmação de verificação completa.
4. Reduzir `native_decide` no SFModel, trocando checkers grandes por provas
   estruturais ou decomposições menores com `decide` do kernel.
