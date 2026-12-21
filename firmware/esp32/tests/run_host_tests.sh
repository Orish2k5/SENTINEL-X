#!/usr/bin/env sh
set -eu

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
PACKAGE_ROOT="$(CDPATH= cd -- "$SCRIPT_DIR/../../.." && pwd)"
COMPONENT="$PACKAGE_ROOT/firmware/esp32/components/uart_bridge"
CC_BIN="${CC:-gcc}"

OUT_A="$SCRIPT_DIR/test_uart_bridge_core"
"$CC_BIN" -std=c11 -Wall -Wextra -Werror -pedantic \
  -I"$COMPONENT/include" \
  "$COMPONENT/src/sx_uart_frame.c" \
  "$COMPONENT/src/sx_bridge_core.c" \
  "$SCRIPT_DIR/test_uart_bridge_core.c" \
  -o "$OUT_A"
"$OUT_A"
rm -f "$OUT_A"

OUT_B="$SCRIPT_DIR/test_gd8b_board_config"
"$CC_BIN" -std=c11 -Wall -Wextra -Werror -pedantic \
  -I"$COMPONENT/include" \
  "$COMPONENT/src/sx_uart_board_config.c" \
  "$SCRIPT_DIR/test_gd8b_board_config.c" \
  -o "$OUT_B"
"$OUT_B"
rm -f "$OUT_B"
