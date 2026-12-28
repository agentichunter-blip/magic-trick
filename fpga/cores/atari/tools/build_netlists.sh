#!/bin/bash
# Regenerate the systems' scanned netlists: Gowin synthesis of each system on its own
# (syn/<system>/syn.tcl), scan insertion (tools/scanify.py -> generated/<system>_sys_ss.v)
# and the save-state table (generated/atari_ss_table.vh). The 5200's VHDL is first
# prepared for Gowin by a52-rtl/make_gowin.sh.
# usage: tools/build_netlists.sh [a78] [a52]   (default: both)
set -euo pipefail
core="$(cd "$(dirname "$0")/.." && pwd)"
G="${GOWIN_IDE:-$core/../../../../toolchains/GowinIDE.app/Contents/Resources/Gowin_EDA/IDE}"
systems=("$@"); [ ${#systems[@]} -eq 0 ] && systems=(a78 a52)
for s in "${systems[@]}"; do
  echo "== $s"
  [ "$s" = a52 ] && (cd "$core/a52-rtl" && ./make_gowin.sh > /dev/null)
  (cd "$core/syn/$s" && DYLD_LIBRARY_PATH="$G/lib" DYLD_FRAMEWORK_PATH="$G/lib" "$G/bin/gw_sh" syn.tcl > syn.log 2>&1) || true
  if grep -q '^ERROR' "$core/syn/$s/syn.log" || [ ! -f "$core/syn/$s/impl/gwsynthesis/${s}_sys.vg" ]; then
    grep '^ERROR' "$core/syn/$s/syn.log" | head -5; echo "synthesis of $s failed (syn/$s/syn.log)"; exit 1
  fi
  extra=()
  python3 "$core/tools/scanify.py" "$core/syn/$s/impl/gwsynthesis/${s}_sys.vg" ${s}_sys \
    "$core/generated/${s}_sys_ss.v" "$core/generated/${s}_sys_ss.json" "${extra[@]+"${extra[@]}"}"
done
(cd "$core" && python3 tools/gen_ss_table.py)
