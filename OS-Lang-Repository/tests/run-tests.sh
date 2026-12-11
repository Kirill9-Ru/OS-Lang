#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build_dir=$(mktemp -d "${TMPDIR:-/tmp}/oslang-tests.XXXXXX")
trap 'rm -rf "$build_dir"' EXIT HUP INT TERM

javac -d "$build_dir" "$root/src/Compiler.java" "$root/tests/CompilerTest.java"
java -cp "$build_dir" CompilerTest
