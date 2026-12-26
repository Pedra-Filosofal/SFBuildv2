#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
RUN=$(mktemp -d "${TMPDIR:-/tmp}/sf-regression.XXXXXX")
trap 'rm -rf "$RUN"' EXIT
CC=${CC:-cc}
CFLAGS=${CFLAGS:--O1 -g}
for source in reported_fixes backlog_fixes; do
    # shellcheck disable=SC2086
    "$CC" -std=c11 $CFLAGS -I"$ROOT" "$ROOT/tests/regression/$source.c" \
        -o "$RUN/$source" || exit 1
done
cd "$RUN"
"$RUN/reported_fixes"
"$RUN/backlog_fixes"
