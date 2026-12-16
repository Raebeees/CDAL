#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
# Linux/Proton launcher for BSX/bsx-approve.py.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PY="${PYTHON:-python3}"
if ! command -v "${PY}" >/dev/null 2>&1; then
    if command -v python >/dev/null 2>&1; then
        PY=python
    else
        echo "Python 3 is required to run bsx-approve.py (set PYTHON to its path)." >&2
        exit 3
    fi
fi
exec "${PY}" "${HERE}/bsx-approve.py" "$@"
