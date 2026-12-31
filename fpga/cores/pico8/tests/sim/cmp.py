import sys,zlib
base,sa,sl=sys.argv[1],float(sys.argv[2]),float(sys.argv[3])
f=[(float(a),h) for a,h in (l.split() for l in open(base+'.fh'))]
def seq(t0,t1):   # distinct pictures in order
    o=[]
    for t,h in f:
        if t0<=t<t1 and (not o or o[-1]!=h): o.append(h)
    return o
a=seq(sa,sl)
if len(sys.argv)>4: f=[(float(a_),h) for a_,h in (l.split() for l in open(sys.argv[4]+".fh"))]; sl=float(sys.argv[5])
b=seq(sl,9e9)
# after the load, the first picture that also came after the save, then how far both go on alike
best=(0,0,0)
for i,h in enumerate(b[:12]):
    for j,x in enumerate(a):
        if x==h:
            n=0
            while i+n<len(b) and j+n<len(a) and b[i+n]==a[j+n]: n+=1
            if n>best[0]: best=(n,i,j)
print('distinct pictures after save %d, after load %d; same run of %d (from load picture %d = save picture %d)'%(len(a),len(b),*best))
try:
    d=open(base+'.ss','rb').read(); z=sum(d[i:i+8]==bytes(8) for i in range(0,len(d),8))*8; print('state %d KiB, zeros %d%%, zlib-1 %d KiB'%(len(d)//1024,100*z//len(d),len(zlib.compress(d,1))//1024))
except OSError: pass
