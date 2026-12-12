#!/bin/sh
set -eu
project_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
test_binary=$(mktemp /tmp/glitcharoo-pico-observer.XXXXXX)
trap 'rm -f "$test_binary"' EXIT
${CC:-cc} -std=c89 -pedantic-errors -O1 -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I "$project_dir/src" \
  "$project_dir/src/pico_observer_core.c" \
  "$project_dir/tests/test_pico_observer_core.c" -o "$test_binary"
ASAN_OPTIONS=detect_leaks=0 "$test_binary"
