#!/usr/bin/env sh
set -eu

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
PACKAGE_ROOT="$(CDPATH= cd -- "$SCRIPT_DIR/../../.." && pwd)"
COMPONENT="$PACKAGE_ROOT/firmware/esp32/components/uart_bridge"
OUT="$SCRIPT_DIR/test_uart_bridge_core"
CC_BIN="${CC:-gcc}"

"$CC_BIN" -std=c11 -Wall -Wextra -Werror -pedantic \
  -I"$COMPONENT/include" \
  "$COMPONENT/src/sx_uart_frame.c" \
  "$COMPONENT/src/sx_bridge_core.c" \
  "$SCRIPT_DIR/test_uart_bridge_core.c" \
  -o "$OUT"
"$OUT"
rm -f "$OUT"
