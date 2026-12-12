#!/bin/sh
set -eu
project_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
test_binary=$(mktemp /tmp/demotest-v61-bridge.XXXXXX)
trap 'rm -f "$test_binary"' EXIT
${CC:-cc} -std=c11 -O1 -g -Wall -Wextra -Werror -Wno-misleading-indentation -fsanitize=address,undefined -fno-omit-frame-pointer -I "$project_dir/src" "$project_dir/src/bridge.c" "$project_dir/tests/test_bridge.c" -o "$test_binary"
# LeakSanitizer cannot run under the restricted ptrace host. This implementation
# performs no dynamic allocation; ASan and UBSan remain enabled.
ASAN_OPTIONS=detect_leaks=0 "$test_binary"
