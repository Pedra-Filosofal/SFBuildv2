# Regressões de campo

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
