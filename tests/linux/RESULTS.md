# Linux local via QEMU TCG — resultados (2026-12-26)

Sem privileges de administrador. O WSL/VirtualMachinePlatform não está habilitado
e não foi usado. O laboratório portátil existente (`.tsan_lab`: QEMU 11.2,
Alpine virt kernel, BusyBox, sysroot Ubuntu 24.04) foi reutilizado. O workspace
local de saída é `C:\Dev\SFBuildv2\.linux_lab` (ignorado pelo Git).

## TSan — header atual `sf_build_v2.h` SHA-256 começando em `8ECB8A9A1305853A`

Os fontes dos harnesses foram copiados para `.linux_lab` antes da compilação
(importante: o include citado procura primeiro o diretório do `.c`; compilar no
diretório antigo do laboratório usaria a cópia antiga do header). Compilados
com `clang --target=x86_64-unknown-linux-gnu --sysroot=<lab>/ub -O1 -g
-fno-omit-frame-pointer -fsanitize=thread -fuse-ld=lld -I C:/Dev/SFBuildv2`.

- `sf_tsan_workflow.c`: profile, reuso, verify, cache/prune, certificados,
  stages, inspect/analyze, árvore/processos.
  `WORKFLOW_DONE failures=0`, `STATUS:0`, `ALL_DONE`, **0 warnings TSan**.
- `sf_tsan_concurrent.c`: 4 threads × builds independentes.
  `RACE_STRESS_DONE bad=0`, `STATUS:0`, `ALL_DONE`, **0 warnings TSan**.

Logs: `.linux_lab/tsan_workflow.log`, `.linux_lab/tsan_concurrent.log`.

## Valgrind 3.22.0 — Ubuntu 24.04 dentro do QEMU

Initramfs Ubuntu base + Valgrind/glibc-dbg/OpenSSH empacotados por
`tests/linux/build_rootfs.py`. O primeiro boot falhou porque `libc6-dbg`
8.14 não correspondia ao `ld-linux` do rootfs 8.8; após incluir `libc6`
2.39-0ubuntu8.14 correspondente, Valgrind iniciou corretamente.

Com `--error-exitcode=99 --leak-check=full --show-leak-kinds=definite
--errors-for-leak-kinds=definite --track-origins=yes`:

- `core_conformance`: `ERROR SUMMARY: 0 errors from 0 contexts`,
  `All heap blocks were freed -- no leaks are possible`, status 0.
- `incremental_oracle 1 3` (cenários determinísticos estendidos + modelo):
  `All heap blocks were freed -- no leaks are possible`, 4.290 allocs/4.290
  frees, `DIFFERENTIAL ORACLE OK`, status 0.

Log: `.linux_lab/valgrind.log`.

## OpenSSH real e distribuição remota

VM QEMU com rootfs Ubuntu + OpenSSH server/client 9.6p1, `sshd` real em
`127.0.0.1:2222`, chave Ed25519, `StrictHostKeyChecking=yes`, `UsePAM=no`,
known_hosts real. Harness `tests/linux/ssh_distributed.c` usa o header atual.

- **workspace compartilhado**: build remoto via SSH `SF_EXECUTED`, produto
  correto, segundo build `SF_REUSED`, edição de entrada executou remoto
  novamente com produto novo, `sf_verify` passou;
- **workspace mapeado** (`SF_Distributed.workspace="/work/map-shared"`):
  workspace local `/work/map-local` ligado por bind mount; comando relativo
  obrigatório (`sh`) e mesma sequência de sucesso/reuso/edição/verify;
- **falha remota**: comando `exit 3` retornou `SF_ERROR` propagando status 3
  em ambos os modos; após restaurar comando, build voltou a executar e produzir
  `c`.

`SSH_CASE shared PASS`, `SSH_CASE mapped PASS`,
`SSH_DISTRIBUTED_STATUS:0`. O log `ssh.log` mostra conexões `Accepted
publickey for root from 127.0.0.1` e `Starting session ...` do daemon real.

Log: `.linux_lab/ssh.log`.

## Limites desta execução local

- TCG single-vCPU, não é Linux nativo em hardware; o CI Ubuntu já cobre nativo.
- Valgrind foi executado nos harnesses de núcleo/incremental, não na suíte
  legada completa (que requer toolchain C para vários testes).
- SSH foi loopback dentro da mesma VM; não cobre latência/WAN multi-host nem
  queda física de rede. O modo mapped foi exercitado via bind mount local.
- Nenhum bug novo do header apareceu nestas execuções; as falhas encontradas
  foram de montagem do laboratório (debug symbols do ld e comando absoluto no
  modo mapped do harness).
