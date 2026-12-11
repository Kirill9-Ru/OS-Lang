#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build_dir=$(mktemp -d "${TMPDIR:-/tmp}/oslang-tests.XXXXXX")
trap 'rm -rf "$build_dir"' EXIT HUP INT TERM

${CC:-cc} -std=c99 -Wall -Wextra -Wpedantic -o "$build_dir/oslang" "$root/src/oslang.c"
"$build_dir/oslang" --version | grep -q "OS-Lang compiler 2.0.0"
"$build_dir/oslang" check "$root/examples/kernel.os.lang"
"$build_dir/oslang" build "$root/examples/kernel.os.lang" -o "$build_dir/kernel.c"
${CC:-cc} -std=c99 -Wall -Wextra -fsyntax-only "$build_dir/kernel.c"
grep -q 'draw_text(' "$build_dir/kernel.c"
grep -q 'extern void launch_app(void);' "$build_dir/kernel.c"
grep -q 'oslang_get_buttons(int \*count)' "$build_dir/kernel.c"

cp "$root/examples/kernel.os.lang" "$build_dir/kernel.os.lang"
(cd "$build_dir" && ./oslang build kernel.os.lang)
test -s "$build_dir/kernel.c"

printf 'unknown_command\n' > "$build_dir/invalid.os.lang"
if "$build_dir/oslang" check "$build_dir/invalid.os.lang" > "$build_dir/error.txt" 2>&1; then
    echo "Expected invalid source to fail" >&2
    exit 1
fi
grep -q 'invalid.os.lang:1: error: Unknown command' "$build_dir/error.txt"

printf 'button x=1 y=2 width=3 height=4\n' > "$build_dir/missing.os.lang"
if "$build_dir/oslang" check "$build_dir/missing.os.lang" > "$build_dir/error.txt" 2>&1; then
    echo "Expected missing parameters to fail" >&2
    exit 1
fi
grep -q 'missing.os.lang:1: error: Missing required parameter' "$build_dir/error.txt"

printf 'if true = false {\n}\n' > "$build_dir/condition.os.lang"
if "$build_dir/oslang" check "$build_dir/condition.os.lang" > "$build_dir/error.txt" 2>&1; then
    echo "Expected invalid equality syntax to fail" >&2
    exit 1
fi
grep -q 'Use `==` for equality' "$build_dir/error.txt"

echo "Native OS-Lang tests passed"
