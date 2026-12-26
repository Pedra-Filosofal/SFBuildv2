#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
RUN=$(mktemp -d "${TMPDIR:-/tmp}/sf-regression.XXXXXX")
trap 'rm -rf "$RUN"' EXIT
CC=${CC:-cc}
CFLAGS=${CFLAGS:--O1 -g}
# shellcheck disable=SC2086
"$CC" -std=c11 $CFLAGS -I"$ROOT" "$ROOT/tests/regression/reported_fixes.c" \
    -o "$RUN/reported_fixes"
cd "$RUN"
"$RUN/reported_fixes"
