#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CORE="$ROOT/firmware/stm32/Core"
MOCK="$ROOT/firmware/stm32/tests/mock_hal"
REPO_PROTOCOL="$ROOT/protocol/c"
# This is a compile-only check with declaration mocks, not a target build.
cc -std=c11 -Wall -Wextra -Werror -pedantic -fsyntax-only \
  -I"$MOCK" -I"$CORE/Inc" -I"$REPO_PROTOCOL" \
  "$CORE/Src/sx_runtime.c"
echo "Runtime integration syntax check: PASS (mock declarations only)"
