import numpy as np, sys
from hudis import ins
D=np.dtype([('pc','<u2'),('mpr','u1',8),('a','u1'),('x','u1'),('y','u1'),('sp','u1'),('p','u1'),('op','u1')])
class T:
    def __init__(s,fn):
        s.ram=np.fromfile(fn,'u1',0x200000); s.t=np.memmap(fn,D,'r',0x200000); s.pc=np.array(s.t['pc']); s.op=np.array(s.t['op'])
    def phys(s,i,a=None): r=s.t[i]; a=int(r['pc']) if a is None else a; return int(r['mpr'][a>>13])<<13|a&0x1fff
    def rd(s,i,a,n=1): return [int(s.ram[s.phys(i,(a+k)&0xffff)]) for k in range(n)]
    def line(s,i):
        r=s.t[i]; pc=int(r['pc']); d=s.rd(i,pc,7); d[0]=int(r['op']); n,x=ins(d,pc)
        return f"{i:9d} {s.phys(i):06x} {pc:04x} {x:24s} A={r['a']:02x} X={r['x']:02x} Y={r['y']:02x} P={r['p']:02x} S={r['sp']:02x}"
    def show(s,a,b): 
        for i in range(a,b): print(s.line(i))
