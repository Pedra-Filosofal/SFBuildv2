#!/bin/sh
set -eu
here=$(CDPATH='' cd "$(dirname "$0")" && pwd)
CC=${CC:-cc}
work=$(mktemp -d "${TMPDIR:-/tmp}/sf-v2-faults.XXXXXXXX")
trap 'rm -rf "$work"' EXIT HUP INT TERM
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror "$here/fault_matrix.c" -o "$work/fault_matrix"
cd "$work"
"$work/fault_matrix"
printf '%s\n' 'FAULT MATRIX GATE OK'
