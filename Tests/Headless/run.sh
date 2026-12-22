#!/usr/bin/env bash
# Builds and runs every engine-independent test suite side by side. Set CXX to choose a compiler.
set -uo pipefail
cd "$(dirname "$0")"
mkdir -p build
names=(); pids=()
for src in test_*.cpp; do
	name="${src%.cpp}"
	( ${CXX:-c++} -std=c++20 -O2 -Wall -Wextra -Werror -I ../../Source/SlipCore/Public -o "build/$name" "$src" && "./build/$name" ) > "build/$name.log" 2>&1 &
	names+=("$name"); pids+=($!)
done
status=0
for i in "${!pids[@]}"; do
	wait "${pids[$i]}" || status=1
	echo "=== ${names[$i]}"; cat "build/${names[$i]}.log"
done
exit $status
