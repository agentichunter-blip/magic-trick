#!/bin/bash
# Build and run the scan-chain state check for one generated system netlist.
# usage: run_ss.sh a26_sys ROM [before] [after]
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; core="$(cd "$here/../.." && pwd)"
oss="${OSS_CAD:-$(cd "$core/../../../.." && pwd)/toolchains/oss-cad-suite}"
export PATH="$oss/bin:$PATH"
sys="$1"; shift
json="$core/generated/${sys}_ss.json"
read -r chain nram words < <(python3 -c "
import json,sys; j=json.load(open('$json')); print(j['chain_length'], len(j['rams']), ','.join(str(r['words']) for r in j['rams']) or '0')")
obj="${SS_SIM_DIR:-$here/obj_$sys}"
verilator ${SS_VFLAGS:-} --cc --exe --build -j 8 -O2 --x-assign fast --x-initial fast -Wno-fatal -Wno-lint -Wno-style \
  --top-module "${sys}_ss" -Mdir "$obj" \
  -CFLAGS "-O2 -DSYS_${SYSDEF:-A26} -DCHAIN_LENGTH=$chain -DRAM_COUNT=$nram -DRAM_WORDS_LIST=$words" \
  "$here/gowin_prims.v" "${SS_NETLIST:-$core/generated/${sys}_ss.v}" "$here/ss_check.cpp" > "$obj.build.log" 2>&1 || { tail -30 "$obj.build.log"; exit 1; }
"$obj/V${sys}_ss" "$@"
