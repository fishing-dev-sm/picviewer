#!/usr/bin/env bash
set -euo pipefail

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
exec xvfb-run -a -s "-screen 0 1440x900x24 +extension GLX +render" \
    python3 "${PROJECT_DIR}/tests/e2e_verify.py"
