#!/usr/bin/env bash
# Runs clang-tidy and cppcheck on the libcube tree. Exit non-zero on any finding
# in our own code; system-header diagnostics are suppressed by HeaderFilterRegex.
set -euo pipefail

cd "$(dirname "$0")/.."
ROOT=$(pwd)
BUILD=${BUILD_DIR:-build}

if [[ ! -f "$BUILD/compile_commands.json" ]]; then
    echo "no compile_commands.json at $BUILD/ — run cmake first" >&2
    exit 1
fi

FILES=()
while IFS= read -r -d '' f; do
    FILES+=("$f")
done < <(find src tests examples -type f \( -name '*.cpp' -o -name '*.cc' \) -print0)

echo "── clang-tidy (${#FILES[@]} files) ──"
clang-tidy -p "$BUILD" --quiet --warnings-as-errors='*' "${FILES[@]}"

echo "── cppcheck ──"
# Tests use the gtest TEST() macro which cppcheck can't parse without the
# full gtest include path; clang-tidy covers them, so skip cppcheck on tests/.
EXAMPLES_ARG=()
if [[ -d examples && -n "$(find examples -maxdepth 3 -name '*.cpp' -print -quit)" ]]; then
    EXAMPLES_ARG=(examples)
fi
cppcheck \
    --error-exitcode=2 \
    --enable=warning,style,performance,portability \
    --inline-suppr \
    --suppress=missingIncludeSystem \
    --suppress=unusedStructMember \
    --suppress=unmatchedSuppression \
    --suppress=useStlAlgorithm \
    --std=c++20 \
    --quiet \
    -I "$ROOT/include" \
    src "${EXAMPLES_ARG[@]}"

echo "lint: ok"
