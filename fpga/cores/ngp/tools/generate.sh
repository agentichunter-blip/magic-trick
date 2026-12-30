#!/bin/bash
# Rebuild generated/ (the CPU's microcode and the changed NGPC_MiSTer files). Usage: tools/generate.sh [out dir]
set -e
H=$(cd "$(dirname "$0")/.." && pwd); O=${1:-$H/generated}; V=$H/vendor/NGPC_MiSTer; mkdir -p "$O"
python3 "$H/tools/microcode.py" "$V/rtl/t900/tables" "$O"; rm -f "$O/optab.h"   # optab.h: only for the simulation
python3 "$H/tools/patch_console.py" "$V" "$O"
