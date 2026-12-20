#!/usr/bin/sh
set -e

NAME=test
OUT=build/other/$NAME

ld -o $OUT -e _start build/other/$NAME.o build/debug/libteastd.a
echo running
$OUT
