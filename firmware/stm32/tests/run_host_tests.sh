#!/usr/bin/env bash
# Host (PC) tests for the STM32 firmware logic.
#
# Nothing here lists individual source files: add a .c under App/*/Src, BSP/*/Src or
# Core/Src/sx_*.c and it is picked up automatically; add an Inc/ folder and it is
# added to the include path automatically.
#
# The only list to maintain is HW_DEPENDENT: files that need the real STM32 HAL (or
# mbedTLS / generated CubeMX headers). They cannot run on a PC, so they are only
# syntax-checked against the declaration mocks in tests/mock_hal.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
STM32_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
REPO_ROOT="$(cd "${STM32_DIR}/../.." && pwd)"
BUILD_DIR="${SCRIPT_DIR}/.build"
MOCK="${SCRIPT_DIR}/mock_hal"
CC="${SX_CC:-${CC:-cc}}"
mkdir -p "${BUILD_DIR}"

HW_DEPENDENT=(
  sx_stm32_adapter.c
  sx_at24c256_hal.c
  sx_platform_port_at24c256.c
  sx_platform_port_template.c
  sx_crypto_mbedtls.c
  sx_runtime.c
)

is_hw_dependent() {
  local name; name="$(basename "$1")"
  for hw in "${HW_DEPENDENT[@]}"; do [[ "$name" == "$hw" ]] && return 0; done
  return 1
}

# Test fixture must precede application include directories so host tests never
# compile against a generated real-device key header.
INCLUDES=(
  "-I${SCRIPT_DIR}/key_provisioning_test"
  "-I${REPO_ROOT}/protocol/c"
)
while IFS= read -r dir; do INCLUDES+=("-I${dir}"); done < <(
  find "${STM32_DIR}/Core" "${STM32_DIR}/App" "${STM32_DIR}/BSP" -type d -name Inc | sort)

PORTABLE_SOURCES=()
HW_SOURCES=()
while IFS= read -r file; do
  if is_hw_dependent "$file"; then HW_SOURCES+=("$file"); else PORTABLE_SOURCES+=("$file"); fi
done < <( {
  find "${STM32_DIR}/App" "${STM32_DIR}/BSP" -type f -name '*.c' -path '*/Src/*'
  find "${STM32_DIR}/Core/Src" -type f -name 'sx_*.c'
} | sort)

COMMON_FLAGS=(-std=c11 -Wall -Wextra -Werror -pedantic)

echo "Portable sources: ${#PORTABLE_SOURCES[@]}   HAL-dependent (syntax only): ${#HW_SOURCES[@]}"

# The firmware keeps a project-local copy of the protocol header (self-contained CubeIDE
# project). It must stay byte-identical to the shared contract header.
cmp -s "${REPO_ROOT}/protocol/c/sentinel_x_protocol_v1.h" "${STM32_DIR}/protocol/c/sentinel_x_protocol_v1.h" \
  || { echo "protocol header copies differ: protocol/c vs firmware/stm32/protocol/c"; exit 1; }

# Every tests/test_*.c is its own program linked with all portable sources.
for test_src in "${SCRIPT_DIR}"/test_*.c; do
  name="$(basename "${test_src}" .c)"
  "${CC}" "${COMMON_FLAGS[@]}" "${INCLUDES[@]}" "${PORTABLE_SOURCES[@]}" "${test_src}" -o "${BUILD_DIR}/${name}"
  "${BUILD_DIR}/${name}"
done

# Syntax-only: declaration mocks emulate nothing (no peripherals, no crypto).
for hw in "${HW_SOURCES[@]}"; do
  "${CC}" "${COMMON_FLAGS[@]}" -fsyntax-only "-I${MOCK}" "${INCLUDES[@]}" "${hw}"
done

python3 "${SCRIPT_DIR}/test_hmac_vector.py"
echo "All STM32 host checks passed."
