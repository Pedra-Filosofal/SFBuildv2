# Regressões de campo e backlog

`reported_fixes.c` reproduz os oito problemas relatados na revisão de campo:

1. checkpoint grande com componentes de diagnóstico repetidos por tarefa
   (formato compacto C/D: descoberta compartilhada por grupo; A/B continua legível);
2. salvamento atômico/arquivo irrelevante no namespace (metadados de diretório não
   entram na identidade; nomes de headers/fontes relevantes continuam entrando);
3. `sfz_free` em inicialização parcial (`workers=0` em inspect/analyze/clean);
4. preservação do executável anterior após falha do linker mesmo com flags extras
   (`-lm`), usando a política explícita `stage_program_link`;
5. inserção de componentes em tempo O(1) amortizado (hash de `(coord,index)`),
   em vez de busca linear O(n²);
6. `SF_EVENT_EXPLAIN` publica `SF_PENDING`/`SF_REUSED` coerente com `dirty`;
7. ambiente padrão continua observado por tarefa, sem entrar no hash global de
   contexto (projeções explícitas isolam variáveis não listadas);
8. espera do scheduler POSIX sem polling: `pidfd`+`poll` no Linux e `kqueue`
   no macOS/BSD; fallback adaptativo só onde o kernel não oferece esses recursos.

Execução local Linux/macOS:

```sh
sh tests/regression/run.sh
```

Windows GCC/Clang:

```powershell
gcc -std=c11 -O1 -g -I C:\Dev\SFBuildv2 tests\regression\reported_fixes.c -o reported_fixes.exe
.\reported_fixes.exe
```

O teste cria diretórios próprios no cwd e deve ser executado em um diretório
temporário vazio. Ele usa o próprio executável como helper de receita C e não
inicia servidores nem toca em estado externo ao diretório de execução.

## Backlog SF-001..SF-006

`backlog_fixes.c` cobre:

- **SF-001:** includes `"data"`, `"data.txt"` e `"data.cfg"` resolvidos em
  fallback; um homônimo criado em `src/` muda a resolução e o executável passa
  de 1 para 2, inclusive com `--cache-objects`. O namespace G/H persiste o
  conjunto de basenames conhecidos; novos basenames irrelevantes são ignorados
  e uma sombra com basename já conhecido invalida, sem lista de extensões.
  Também cobre `__has_include("optional.h")` falso: o scan registra o basename
  consultado, e a criação de `optional.h` invalida o consumidor (incremental
  passa de 1 para 2, com e sem cache).
- **SF-003:** 32 tarefas com 1.023 dependências comuns + 1 exclusiva cada geram
  checkpoint válido (<1 MB) e três builds consecutivos (execução + dois reuses).
  Validação ampliada local: 1.500 tarefas/1.024 dependências idênticas e
  1.500 tarefas/1.023 comuns+1 exclusiva passaram; com G/H o segundo caso
  gerou **13.161.202 bytes** (antes 31,5 MB e originalmente >64 MiB).
- **SF-004:** grupos de descoberta são arrays imutáveis possuídos uma vez pelo
  grupo; tarefas guardam referência + índice hash. O teste de checkpoint
  compartilhado exercita `--explain` depois de recarregar e alterar a última
  dependência. Medição load-only Windows (1500×1024 idênticas): pico RSS
  **76,5 MB → 18,6 MB**.
- **SF-005:** `SF_Project.environment` aceita projeção (`NULL` = conservador,
  lista vazia = nenhuma variável, lista = somente as nomeadas). O digest é
  cacheado por época/política; teste confirma que variável omitida não
  recompila, a selecionada recompila e o modo padrão continua conservador.
- **SF-006:** `benchmark_diagnostics.c` testa 2.000..64.000 entradas, consulta
  atual e histórica O(1) amortizado, e alteração da última entrada. Saída
  observada (ms CPU, relógio com resolução de 1 ms):

```
entries insert_ms current_lookup_ms old_index_build_ms old_lookup_ms
2000    0.000     0.000             0.000              0.000
4000    1.000     0.000             0.000              0.000
8000    1.000     0.000             0.000              0.000
16000   1.000     0.000             1.000              0.000
32000   3.000     1.000             0.000              1.000
64000   6.000     1.000             1.000              1.000
```

SF-002 é coberto em `reported_fixes.c`: `put()` usa `fputs(...) >= 0`; escrita
de depfile também verifica retorno. A suíte `run.sh` compila e executa os dois
programas.

- **SF-007:** formato G/H substitui caminhos repetidos dentro de cada grupo por
  um dicionário global de caminhos (`uint32_t` refs); leitura de A..H
  permanece compatível. 1.500 tarefas semelhantes passaram de 31,5 MB para
  13,2 MB; caminhos longos deixam de multiplicar o custo por grupo.

### Follow-up SF-003 / SF-005

- `sfz_diagnostic_room(written, namespace_bytes)` desconta o checksum de 32
  bytes, o namespace serializado e o marcador de 4 bytes; o efetivo é
  `min(16 MiB, espaço restante)`. `cache_and_budget_contract()` testa a
  aritmética; a suíte também passa compilada com
  `-DSFZ_CHECKPOINT_LIMIT=650000u`, forçando a omissão dos diagnósticos e
  publicando o checkpoint essencial (537.278 bytes) com reuso.
- O cache de ambiente preserva o ponteiro inicial da projeção e compara o
  conteúdo das listas, então 64 consultas iguais geram uma entrada; duas listas
  vazias distintas produzem o mesmo digest e uma única entrada. O cache e o
  digest padrão são reinicializados no início de `sfz_accept`, antes da
  revalidação independente.
