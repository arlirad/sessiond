#!/bin/sh
# Host tests: the session registry runs without Astia or D-Bus.
set -eu

root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
out=${SESSIOND_TEST_BUILD:-${TMPDIR:-/tmp}/sessiond-test}
cc=${CC:-cc}

mkdir -p "$out"

$cc -std=c11 -Wall -Wextra -Werror -pedantic -I"$root/src" \
    "$root/tests/session_test.c" "$root/src/sessiond.c" -o "$out/session_test"
"$out/session_test"
