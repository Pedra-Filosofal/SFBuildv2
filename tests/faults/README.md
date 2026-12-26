# Persistence fault-injection and crash-recovery matrix

`fault_matrix.c` builds the real header with `SF_BUILD_TEST_FAULTS`. In normal
builds those hooks do not exist; the test hook is a single optional function
pointer in the implementation translation unit.

Injected points:

| Point | Simulates |
|---|---|
| `SF_FAULT_STAGE` | temp file creation failure before `mkstemp` |
| `SF_FAULT_PUBLISH_BEFORE` | failure before atomic replace (wire/state/cache/products copied through `sfz_publish`) |
| `SF_FAULT_PUBLISH_AFTER` | rename happened, acknowledgement lost |
| `SF_FAULT_PRODUCT_BEFORE/AFTER` | staged program-link product rename failed / ack lost |
| `SF_FAULT_CHECKPOINT_SYNC` | `_commit`/`fsync` failure before checkpoint publication |
| `SF_FAULT_DIRECTORY_SYNC` | POSIX directory fsync failure after publication |
| `SF_FAULT_LOCK` | checkpoint lock acquisition failure |

Scenarios executed (compile `-std=c11 -O1 -g -Wall -Wextra -Werror`):

- product staged-link publish failure before/after rename;
- checkpoint publish failure before/after rename;
- actual **process crash** (`_Exit(86)`) at the publish hook before and after the
  checkpoint rename, followed by parent recovery (child mode `__crash`);
- checkpoint `fsync`/`_commit` failure;
- temp creation failure for checkpoint and staged product;
- lock acquisition failure;
- cache blob publish failure (best-effort store: build still succeeds),
  cache entry publish failure, and first restore copy failure with successful
  execute fallback;
- cooperative cancellation with `keep_going`, two independent tasks: exactly
  one task starts before cancel, build errors, no checkpoint promotion; next
  normal build executes both and produces correct bytes;
- source mutation from the scheduler callback after initial observation:
  post-execution reobservation rejects acceptance, next build converges.

Passing output on Windows/GCC:

```text
FAULT_CASE product publish before rename  fired=1
FAULT_CASE product publish after rename   fired=1
FAULT_CASE checkpoint publish before rename fired=1
FAULT_CASE checkpoint publish after rename fired=1
FAULT_CASE checkpoint fsync/commit failure fired=1
FAULT_CASE checkpoint temp creation failure fired=1
FAULT_CASE staged product temp failure    fired=1
FAULT_CASE lock acquisition failure       fired=1
FAULT_CASE cache blob/entry/restore failures fired=1
FAULT_CASE cancel with keep-going         fired=1
FAULT_CASE source mutation during build   fired=1
FAULT_CASE crash before checkpoint rename fired=1
FAULT_CASE crash after checkpoint rename  fired=1
FAULT MATRIX OK
```

Run Windows gate from PowerShell `tools/run-full-suite.ps1` or:
`powershell -NoProfile -ExecutionPolicy Bypass -File tests/faults/run-faults.ps1`.
POSIX runner: `sh tests/faults/run-faults.sh`.

Scope limits: faults are injected at library-owned persistence/publish points;
ordinary compiler outputs are written directly by the child process to their
final paths (not staged by the engine), so an OS-level disk-full partial write
inside an arbitrary compiler is not emulated here. Cache blob failure is
intentionally non-fatal (best-effort cache), verified by the build returning
`SF_EXECUTED` while the hook fired. Directory fsync is POSIX-only.
