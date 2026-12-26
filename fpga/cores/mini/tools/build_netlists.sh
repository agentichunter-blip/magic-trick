#!/bin/bash
# Regenerate the systems' scanned netlists: Gowin synthesis of each system on its own
# (syn/<system>/syn.tcl), scan insertion (tools/scanify.py -> generated/<system>_sys_ss.v)
# and the save-state table (generated/mini_ss_table.vh).
# usage: tools/build_netlists.sh [a26] [ab] [c8]   (default: all three)
set -euo pipefail
core="$(cd "$(dirname "$0")/.." && pwd)"
G="${GOWIN_IDE:-$core/../../../../toolchains/GowinIDE.app/Contents/Resources/Gowin_EDA/IDE}"
systems=("$@"); [ ${#systems[@]} -eq 0 ] && systems=(a26 ab c8)
for s in "${systems[@]}"; do
  echo "== $s"
  (cd "$core/syn/$s" && DYLD_LIBRARY_PATH="$G/lib" DYLD_FRAMEWORK_PATH="$G/lib" "$G/bin/gw_sh" syn.tcl > syn.log 2>&1) || true
  if grep -q '^ERROR' "$core/syn/$s/syn.log" || [ ! -f "$core/syn/$s/impl/gwsynthesis/${s}_sys.vg" ]; then
    grep '^ERROR' "$core/syn/$s/syn.log" | head -5; echo "synthesis of $s failed (syn/$s/syn.log)"; exit 1
  fi
  extra=()
  # the Arduboy's program flash is reloaded from the game file, not kept in states
  [ "$s" = ab ] && extra=(--not-in-state '^rom_(lo|hi)_')
  python3 "$core/tools/scanify.py" "$core/syn/$s/impl/gwsynthesis/${s}_sys.vg" ${s}_sys \
    "$core/generated/${s}_sys_ss.v" "$core/generated/${s}_sys_ss.json" "${extra[@]+"${extra[@]}"}"
done
(cd "$core" && python3 tools/gen_ss_table.py)
