#!/usr/bin/env bash
# Single entry point for all host-side tests in the repository.
# Each component keeps its own tests next to its code; add a line to RUNNERS when a new
# component (esp32, edge, pc-app) gets a runnable test script.
set -euo pipefail
REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"

RUNNERS=(
  "firmware/stm32/tests/run_host_tests.sh"
  "tools/scripts/verify_vectors.py"
)

for runner in "${RUNNERS[@]}"; do
  echo "=== ${runner}"
  case "${runner}" in
    *.py) python3 "${REPO_ROOT}/${runner}" ;;
    *)    bash    "${REPO_ROOT}/${runner}" ;;
  esac
done
echo "ALL TESTS PASSED"
