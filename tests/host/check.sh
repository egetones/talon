#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
# Compare the C header layout with the layout the Python reader assumes.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
${CC:-cc} -Wall -Werror -I"$root/include" -I/usr/include "$here/layout.c" -o "$tmp/layout"
"$tmp/layout" > "$tmp/actual.json"
python3 - "$tmp/actual.json" "$here/expected.json" "$root/tools" <<'PY'
import json, sys
sys.path.insert(0, sys.argv[3])
import talon_read
actual = json.load(open(sys.argv[1]))
expected = json.load(open(sys.argv[2]))
assert actual == expected, (actual, expected)
assert talon_read.HEADER.size == actual["size"]
assert talon_read.MAX_RECORD_SIZE == actual["max_record"]
assert talon_read.EXPECTED_VERSION == actual["event_version"]
print("layout ok")
PY
