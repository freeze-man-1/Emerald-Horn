"""sd.py trace bank logical_start end : static listing"""
import sys; from tr import *
def listing(ram,bank,a,b):
    out=[]
    while a<b:
        p=(bank<<13)|(a&0x1fff); d=[int(x) for x in ram[p:p+7]]
        if d[0]==0x20 and (d[1]|d[2]<<8) in FC: n,x=6,f"FARCALL {FC[d[1]|d[2]<<8]:02x}:${d[4]|d[5]<<8:04x}"
        elif d[0]==0x20 and (d[1]|d[2]<<8)==0x3b1e and d[3]==0x2c: n,x=6,f"BIOSCALL ${d[4]|d[5]<<8:04x}"
        elif isa_bad(d[0]): n,x=1,'.db $%02x'%d[0]
        else: n,x=ins(d,a)
        out.append(f"{a:04x}  {' '.join('%02x'%v for v in d[:n]):21s} {x}"); a+=n
        if x in('RTS','RTI') or x.startswith(('JMP','BRA')): out.append('')
    return out
import hudis
isa_bad=lambda o: hudis.R[o][0]=='ILL'
FC={}
def farcalls(ram):
    # stubs in bank $68 at $48xx: PHP PHA LDA #bank BRA $488b
    for a in range(0x4800,0x48b0):
        p=0x68<<13|a&0x1fff; d=ram[p:p+6]
        if d[0]==0x08 and d[1]==0x48 and d[2]==0xa9: FC[a]=int(d[3])
if __name__=='__main__':
    ram=np.fromfile(sys.argv[1],'u1',0x200000); farcalls(ram)
    print({hex(k):hex(v) for k,v in FC.items()}) if '-v' in sys.argv else 0
    print('\n'.join(listing(ram,int(sys.argv[2],16),int(sys.argv[3],16),int(sys.argv[4],16))))
