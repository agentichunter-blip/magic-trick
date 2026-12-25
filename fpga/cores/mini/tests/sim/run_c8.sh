#!/bin/bash
# run_c8.sh ROM OPTS FRAMES : the RTL against tools/c8_ref.py, frame by frame
set -e
here=$(cd "$(dirname "$0")" && pwd); mini=$here/../..
export PATH=${OSS_CAD:-$mini/../../../../toolchains/oss-cad-suite}/bin:$PATH
obj=${C8_SIM_DIR:-/tmp/c8_obj}; ft=${C8_FT:-60000}
if [ ! -x $obj/Vc8_sys ] || [ $mini/c8-rtl/c8_sys.v -nt $obj/Vc8_sys ] || [ $here/c8_tb.cpp -nt $obj/Vc8_sys ]; then
  verilator --cc --exe --build -O2 -Wno-fatal -Wno-lint --public-flat-rw -GFRAME_TICKS=$ft -CFLAGS "-O2 -DFRAME_TICKS_TB=$ft" \
    -Mdir $obj $mini/c8-rtl/c8_sys.v $here/c8_tb.cpp -o Vc8_sys >/dev/null
fi
rom=$1; opts=$2; frames=$3; w=$obj/run; mkdir -p $w
python3 -c "
import random; r=random.Random(7); out=[]; k=0
while len(out)<$frames:
    k = 0 if r.random()<0.35 else (1<<r.randrange(16)) | ((1<<r.randrange(16)) if r.random()<0.2 else 0)
    out += ['%x'%k]*r.randrange(2,25)
open('$w/keys','w').write('\n'.join(out[:$frames])+'\n')"
$obj/Vc8_sys $mini/board-rtl/mini_c8_font.hex "$rom" $w/keys $frames $opts $w/rtl.txt
python3 $mini/tools/c8_ref.py run "$rom" $w/keys $frames $opts $w/ref.txt
python3 - "$w/rtl.txt" "$w/ref.txt" "$(basename "$rom")" <<'PY'
import sys
a=open(sys.argv[1]).read().split('\n'); b=open(sys.argv[2]).read().split('\n')
changes=len(set(l.rsplit(' ',2)[0] for l in b if l))
for i,(x,y) in enumerate(zip(a,b)):
    if x.split()!=y.split():
        xs,ys=x.split(),y.split()
        diff=[j for j in range(len(ys)) if j>=len(xs) or xs[j]!=ys[j]]
        print('FAIL %s frame %d: %d words differ, first %s (rtl %s ref %s)'%(sys.argv[3],i,len(diff),diff[0],xs[diff[0]] if diff[0]<len(xs) else '-',ys[diff[0]])); sys.exit(1)
print('PASS %s: %d frames, %d different pictures'%(sys.argv[3],len(b)-1,changes))
PY
