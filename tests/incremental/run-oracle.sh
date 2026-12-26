#!/bin/sh
# POSIX runner for the horizontal incremental differential oracle.
# Usage: CC=clang sh tests/incremental/run-oracle.sh [seeds] [steps]
set -eu
here=$(CDPATH='' cd "$(dirname "$0")" && pwd)
src=$(CDPATH='' cd "$here/../.." && pwd)
CC=${CC:-cc}
seeds=${1:-20}
steps=${2:-25}
work=$(mktemp -d "${TMPDIR:-/tmp}/sf-v2-oracle.XXXXXXXX")
trap 'rm -rf "$work"' EXIT HUP INT TERM
"$CC" -std=c11 -O2 -Wall -Wextra -Werror ${CFLAGS:-} "$here/differential_oracle.c" -o "$work/differential_oracle"
cd "$work"
"$work/differential_oracle" "$seeds" "$steps"
printf '%s\n' 'INCREMENTAL GATE OK'
