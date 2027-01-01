#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
p="$root/ports/con-nx2"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cc -std=c11 -O2 -Wall -Wextra -Werror -DCJSON_NESTING_LIMIT=32 $(pkg-config --cflags libcurl) "$p/con_catalog.c" "$p/con_http.c" "$p/third_party/cjson/cJSON.c" "$root/tests/test_con_catalog.c" $(pkg-config --libs libcurl) -lm -o "$tmp/test"
"$tmp/test"
